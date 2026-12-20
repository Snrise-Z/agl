#include "common/aglShaderProgramArchive.h"

#include <nn/os/os_TickTypes.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <heap/seadHeap.h>

#include "common/aglShader.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderProgramEdit.h"
#include "common/aglShaderSource.h"
#include "detail/aglRootNode.h"

namespace agl {

// The destructor is the key function of ShaderProgramEdit, so it is defined here, next to the
// archive that frees the edits: this is where the original emits the vtable, and having the body
// in this translation unit lets Buffer<ShaderProgramEdit>::freeBuffer inline it.
ShaderProgramEdit::~ShaderProgramEdit() {
    mMacroIndices.freeBuffer();
}

ShaderProgramArchive::ShaderProgramArchive() {
    detail::RootNode::setNodeMeta(this, "Icon = LAYOUT, Security = agl_shader");
}

ShaderProgramArchive::~ShaderProgramArchive() {
    destroy();
}

void ShaderProgramArchive::destroy() {
    destroyResFile_();

    mShaderPrograms.freeBuffer();

    if (mBinaryShaderArchive.isValid()) {
        mBinaryShaderArchive.cleanUp();
        mBinaryShaderArchive = ResBinaryShaderArchive();
    }

    if (mNVNbufferAddr.isValid()) {
        mNVNbufferAddr.deleteGPUMemBlock();
        mNVNbufferAddr.invalidate();
    }

    mSetUpCounter = 0;
}

// NON_MATCHING: register allocation and instruction scheduling only; the resource sizes are
// extended with a different load width and the archive flag update is emitted in the opposite
// order, but the control flow and the computed shader binary indices are identical.
void ShaderProgramArchive::createWithOption(ResBinaryShaderArchive binary_shader_archive,
                                            ResShaderArchive shader_archive, u32 option,
                                            sead::Heap* heap) {
    mBinaryShaderArchive = binary_shader_archive;
    mFlags = (option & 4) ? static_cast<u16>(mFlags | 1) : static_cast<u16>(mFlags & ~1u);

    if (mBinaryShaderArchive.isValid()) {
        mBinaryShaderArchive.setUp(true);

        const s32 binary_program_num = mBinaryShaderArchive.getResBinaryShaderProgramNum();
        if (binary_program_num >= 1)
            mShaderPrograms.tryAllocBuffer(binary_program_num, heap);

        ResBinaryShaderProgramArray binary_programs =
            mBinaryShaderArchive.getResBinaryShaderProgramArray();
        s32 program_index = 0;
        for (ResBinaryShaderProgramArray::constIterator it = binary_programs.constBegin();
             it != binary_programs.constEnd(); ++it, ++program_index) {
            ResBinaryShaderProgram binary_program(&*it);
            ShaderProgram& program = mShaderPrograms[program_index];
            program.initialize(binary_program, heap);

            const u64 gpu_addr = pfnc_nvnBufferGetAddress(&mBinaryShaderArchive.ref().mBuffer);

            const s32 variation_num = program.mVariationBuffer->mVariationBuffer.getVariationNum();
            for (s32 variation_index = 0; variation_index < variation_num; ++variation_index) {
                ShaderProgram* variation;
                if (variation_index == 0)
                    variation = program.mVariationBuffer->mVariationBuffer.mProgram;
                else
                    variation = &program.mVariationBuffer->mVariationBuffer
                                     .mVariations[variation_index - 1];
                variation->mNVNprogramPtr = reinterpret_cast<void*>(gpu_addr);

                for (s32 type = 0; type < cShaderType_Num; ++type) {
                    Shader* shader = variation->getShader(static_cast<ShaderType>(type));

                    s32 source_index;
                    if (mBinaryShaderArchive.ref().mEndian & 8) {
                        source_index = program_index;
                    } else if (type != cShaderType_Compute) {
                        if ((binary_program.ref().mKind & (1 << type)) == 0)
                            continue;

                        source_index =
                            binary_program.ref().mBaseIndex +
                            (((binary_program.ref().mKind >> 2) & 1) | 2) * variation_index + type;
                    } else {
                        if ((binary_program.ref().mKind & 8) == 0)
                            break;

                        source_index = binary_program.ref().mBaseIndex + variation_index;
                    }

                    if (source_index == -1)
                        continue;

                    ResShaderBinary binary =
                        mBinaryShaderArchive.getResShaderBinaryArray().get(source_index);
                    shader->setBinary(binary.ptr() + 1);

                    const u32 shader_info = binary.ref().mDataOffset;
                    u64 info = shader_info >> 20;
                    info |= static_cast<u64>(shader_info & 0x3f) << 56;
                    info |= (shader_info << 4) & 0xff0000;
                    info |= static_cast<u64>((shader_info >> 6) & 0x3f) << 48;
                    shader->mShaderInfo = info;
                }
            }
        }
    }

    setResShaderArchive_(shader_archive, heap);

    for (s32 i = 0; i < mShaderPrograms.size(); ++i) {
        ShaderProgram& program = mShaderPrograms[i];
        program.reserveSetUpAllVariation();
        mVariationNum += program.mVariationBuffer->mVariationBuffer.getVariationNum() + 1;
    }
}

// NON_MATCHING: register allocation and instruction scheduling only (an extra callee-saved
// register is used and the stack frame is slightly larger); the same buffers are allocated, their
// elements initialized in the same order, the same shader sources are marked as referenced and
// everything is freed again.
void ShaderProgramArchive::setResShaderArchive_(ResShaderArchive shader_archive, sead::Heap* heap) {
    destroyResFile_();

    if (!shader_archive.isValid())
        return;

    mResShaderArchive = shader_archive;
    mResShaderArchive.setUp();

    if (!mBinaryShaderArchive.isValid()) {
        const s32 program_num = mResShaderArchive.getResShaderProgramNum();
        if (program_num >= 1)
            mShaderPrograms.tryAllocBuffer(program_num, heap);
    }

    ResShaderProgramArray programs = mResShaderArchive.getResShaderProgramArray();
    ResShaderSourceArray sources = mResShaderArchive.getResShaderSourceArray();

    const s32 source_num = sources.getNum();
    if (source_num >= 1)
        mShaderSources.tryAllocBuffer(source_num, heap);

    if (source_num >= 1) {
        mShaderSourceTexts.tryAllocBuffer(source_num, heap);
        mShaderSourceNames.tryAllocBuffer(source_num, heap);
    }

    mShaderProgramEdits.tryAllocBuffer(mShaderPrograms.size(), heap);

    const s32 program_num = programs.getNum();
    if (source_num != 0) {
        bool is_referenced[1024];

        for (s32 i = 0; i < source_num; ++i) {
            is_referenced[i] = false;
            for (ResShaderProgramArray::constIterator it = programs.constBegin();
                 it != programs.constEnd(); ++it) {
                const ResShaderProgram program(&*it);
                if (program.ref().mSourceIndex[0] == i || program.ref().mSourceIndex[1] == i ||
                    program.ref().mSourceIndex[2] == i || program.ref().mSourceIndex[3] == i) {
                    is_referenced[i] = true;
                    break;
                }
            }
        }

        s32 source_index = 0;
        for (ResShaderSourceArray::constIterator it = sources.constBegin();
             it != sources.constEnd(); ++it, ++source_index) {
            ShaderSource& source = mShaderSources[source_index];
            source.initialize(this, source_index, ResShaderSource(&*it),
                              is_referenced[source_index], heap);
        }
    }

    nn::os::GetSystemTick();

    if (program_num != 0) {
        s32 program_index = 0;
        for (ResShaderProgramArray::constIterator it = programs.constBegin();
             it != programs.constEnd(); ++it, ++program_index) {
            ResShaderProgram program(&*it);
            mShaderPrograms[program_index].initialize(program, heap);
            mShaderProgramEdits[program_index].initialize(this, program_index, program, heap);
        }
    }

    nn::os::GetSystemTick();

    for (s32 i = 0; i < mShaderSources.size(); ++i) {
        if (mShaderSources[i].mFlags & 1)
            mShaderSources[i].expand();
    }

    for (s32 i = 0; i < mShaderProgramEdits.size(); ++i)
        mShaderProgramEdits[i].updateRawText();

    for (s32 i = 0; i < mShaderSources.size(); ++i)
        mShaderSources[i].mFlags &= ~1u;
}

void ShaderProgramArchive::destroyResFile_() {
    if (mResShaderArchive.isValid()) {
        mShaderProgramEdits.freeBuffer();
        mShaderSourceTexts.freeBuffer();
        mShaderSourceNames.freeBuffer();
        mShaderSources.freeBuffer();
    }

    mResShaderArchive = ResShaderArchive();
}

// NON_MATCHING: the loop pointer and counter updates are emitted in the opposite order; the
// shader sources and program edits are visited and cleared in the same order.
void ShaderProgramArchive::setUp() {
    nn::os::GetSystemTick();

    for (ShaderSource& source : mShaderSources) {
        if (source.mFlags & 1)
            source.expand();
    }

    for (ShaderProgramEdit& edit : mShaderProgramEdits)
        edit.updateRawText();

    for (ShaderSource& source : mShaderSources)
        source.mFlags &= ~1u;

    setUp_((mFlags & 1) != 0);
}

bool ShaderProgramArchive::setUp_(bool use_binary) {
    ++mSetUpCounter;

    nn::os::GetSystemTick();

    for (ShaderProgramEdit& edit : mShaderProgramEdits) {
        if ((edit.mFlags & 1) == 0)
            continue;

        ShaderProgram& program = edit.mArchive->mShaderPrograms[edit.mProgramIndex];
        ShaderProgram* variation;
        if (edit.mVariationIndex == 0)
            variation = program.mVariationBuffer->mVariationBuffer.mProgram;
        else
            variation =
                &program.mVariationBuffer->mVariationBuffer.mVariations[edit.mVariationIndex - 1];

        variation->mFlags |= 0xa;
        variation->validate_();
    }

    if (mShaderPrograms.size() != 0) {
        if (!use_binary) {
            for (ShaderProgram& program : mShaderPrograms) {
                program.mVariationBuffer->mVariationBuffer.mShaderProgramEdit = mShaderProgramEdit;
                if (program.setUpAllVariation(false))
                    return false;
            }
        } else {
            for (ShaderProgram& program : mShaderPrograms)
                program.mVariationBuffer->mVariationBuffer.mShaderProgramEdit = mShaderProgramEdit;
        }
    }

    nn::os::GetSystemTick();

    if (mListener)
        mListener->onSetUp(this);

    return true;
}

int ShaderProgramArchive::searchShaderProgramIndex(const sead::SafeString& name) const {
    const s32 program_num = mShaderPrograms.size();
    const ShaderProgram* const programs = mShaderPrograms.getBufferPtr();
    for (s32 i = 0; i != program_num; ++i) {
        if (programs[i].mVariationBuffer->mName == name)
            return i;
    }

    return -1;
}

}  // namespace agl
