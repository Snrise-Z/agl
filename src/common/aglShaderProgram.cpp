#include "common/aglShaderProgram.h"

#include <cstring>
#include <basis/seadNew.h>
#include <heap/seadHeap.h>

#include "common/aglDrawContext.h"
#include "common/aglShaderBinaryData.h"
#include "common/aglShaderCompileInfo.h"
#include "common/aglShaderProgramEdit.h"
#include "detail/aglDynamicUniformBlock.h"
#include "detail/aglShaderStorageBlock.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "driver/aglNVNMgr.h"

namespace agl {

ShaderProgram::ShaderProgram()
    : mVariationBuffer(nullptr), mFlags(0), mVariationIndex(0), mNVNprogramPtr(nullptr),
      mNVNprogramFlag(0) {}

// NON_MATCHING: the display list's GPU memory address is copied to the stack in reverse
// member order and its redundant non-null check is folded away; the call and effect are
// identical.
ShaderProgram::~ShaderProgram() {
    destroyLocationBuffers();

    if (mVariationBuffer->mVariationBuffer.mUnused) {
        if (mShaderDisplayList.getBuffer().isValid())
            mShaderDisplayList.getBuffer().deleteGPUMemBlock();
    }

    if (mVariationIndex == 0 && mVariationBuffer) {
        delete mVariationBuffer;
        mVariationBuffer = nullptr;
    }

    if (mFlags & 1)
        pfnc_nvnProgramFinalize(&mNVNprogram);

    mFlags &= ~1;
}

// NON_MATCHING: the loop counter and the variation pointer are updated in the opposite
// order; the iteration and the freed buffers are identical.
void ShaderProgram::destroyLocationBuffers() {
    mAttributeLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mAttributeLocations.freeBuffer();

    mUniformLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformLocations.freeBuffer();

    mSamplerLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mSamplerLocations.freeBuffer();

    mImageLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mImageLocations.freeBuffer();

    mUniformBlockLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformBlockLocations.freeBuffer();

    mShaderStorageBlockLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mShaderStorageBlockLocations.freeBuffer();
}

// NON_MATCHING: the heap object is zero-initialized as one block instead of field by field
// and the field stores are scheduled differently; the constructed object is identical.
void ShaderProgram::initializeVariation(const sead::SafeString& name, s32 num, sead::Heap* heap) {
    mVariationBuffer = new (heap, 8) VariationBufferHolder();

    mVariationBuffer->mVariationBuffer.mVariationDefault = nullptr;
    mVariationBuffer->mVariationBuffer.mUniformBlockSymbols = nullptr;
    mVariationBuffer->mName = name;
    mVariationBuffer->mVariationBuffer.mProgram = this;
    mVariationBuffer->mVariationBuffer.mShaderProgramEdit = nullptr;
    mVariationBuffer->mVariationBuffer.mNumShaderTypes = cShaderType_Num;
    mVariationBuffer->mVariationBuffer.mRegisterUniformBlockIndex = 0;
    mVariationBuffer->mVariationBuffer.mUnused = nullptr;
    mShaderDisplayList.setDisplayName(mVariationBuffer->mName.cstr());

    if (num >= 1)
        mVariationBuffer->mVariationBuffer.mMacros.tryAllocBuffer(num, heap);
}

// NON_MATCHING: the safe string temporaries and the macro field stores are scheduled
// differently, which changes the stack frame layout; the built macros are identical.
void ShaderProgram::initialize_(const sead::SafeString& name, ResShaderVariationArray variations,
                                sead::Heap* heap) {
    initializeVariation(name, variations.ref().mNum, heap);

    s32 index = 0;
    for (ResShaderVariationArray::constIterator it = variations.constBegin();
         it != variations.constEnd(); ++it, ++index) {
        ResShaderVariation variation(&*it);
        VariationBuffer::Macro& macro = mVariationBuffer->mVariationBuffer.mMacros[index];

        macro.mName = variation.getName();
        macro.mID = variation.getID();
        macro.mVariationNum = 1;

        s32 valueNum = variation.ref().mValueNum;
        if (valueNum >= 1) {
            macro.mValues.tryAllocBuffer(valueNum, heap);
            for (s32 i = 0; i < valueNum; ++i)
                macro.mValues[i] = variation.getValue(i);
        }
    }

    mVariationBuffer->mVariationBuffer.create(heap);
}

// NON_MATCHING: the default-array offsets are evaluated in a different order and the loop
// registers are allocated differently; the stored offsets and index are identical.
void ShaderProgram::initialize(ResShaderProgram res, sead::Heap* heap) {
    if (!mVariationBuffer)
        initialize_(res.getName(), res.getResShaderVariationArray(), heap);

    VariationBuffer& buffer = mVariationBuffer->mVariationBuffer;
    buffer.mVariationDefault = res.getResShaderVariationDefaultArray().ptr();
    buffer.mUniformBlockSymbols = reinterpret_cast<const ResShaderSymbolArrayData*>(
        reinterpret_cast<uintptr_t>(res.getResShaderVariationDefaultArray().ptr()) +
        res.getResShaderVariationDefaultArray().ref().mSize);

    if (!buffer.mUniformBlockSymbols || buffer.mUniformBlockSymbols->mNum == 0)
        return;

    ResShaderSymbolArray symbols(buffer.mUniformBlockSymbols);
    for (ResShaderSymbolArray::constIterator it = symbols.constBegin(); it != symbols.constEnd();
         ++it) {
        ResShaderSymbol symbol(&*it);
        if (ShaderCompileInfo::getRegitserUniformBlockName() == symbol.getName())
            buffer.mRegisterUniformBlockIndex = symbol.getIndex();
    }
}

// NON_MATCHING: the name/variation offset addition is emitted with its operands swapped
// (the addition is commutative); the arguments are identical.
void ShaderProgram::initialize(ResBinaryShaderProgram res, sead::Heap* heap) {
    initialize_(res.getName(), res.getResShaderVariationArray(), heap);
}

void ShaderProgram::createAttribute(s32 num, sead::Heap* heap) {
    mAttributeLocations.tryAllocBuffer(num, heap);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mAttributeLocations.tryAllocBuffer(num, heap);
}

void ShaderProgram::setAttributeName(s32 index, const sead::SafeString& name) {
    mAttributeLocations[index].setName(name);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mAttributeLocations[index].setName(name);
}

void ShaderProgram::createUniform(s32 num, sead::Heap* heap) {
    mUniformLocations.tryAllocBuffer(num, heap);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformLocations.tryAllocBuffer(num, heap);
}

void ShaderProgram::setUniformName(s32 index, const sead::SafeString& name) {
    mUniformLocations[index].setName(name);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformLocations[index].setName(name);
}

void ShaderProgram::destroyUniform() {
    mUniformLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformLocations.freeBuffer();
}

void ShaderProgram::createSamplerLocation(s32 num, sead::Heap* heap) {
    mSamplerLocations.tryAllocBuffer(num, heap);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mSamplerLocations.tryAllocBuffer(num, heap);
}

void ShaderProgram::setSamplerLocationName(s32 index, const sead::SafeString& name) {
    mSamplerLocations[index].setName(name);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mSamplerLocations[index].setName(name);
}

void ShaderProgram::destroySamplerLocation() {
    mSamplerLocations.freeBuffer();
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mSamplerLocations.freeBuffer();
}

void ShaderProgram::createImageLocation(s32 num, sead::Heap* heap) {
    mImageLocations.tryAllocBuffer(num, heap);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mImageLocations.tryAllocBuffer(num, heap);
}

void ShaderProgram::setImageLocationName(s32 index, const sead::SafeString& name) {
    mImageLocations[index].setName(name);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mImageLocations[index].setName(name);
}

void ShaderProgram::createUniformBlock(s32 num, sead::Heap* heap) {
    mUniformBlockLocations.tryAllocBuffer(num, heap);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformBlockLocations.tryAllocBuffer(num, heap);
}

void ShaderProgram::setUniformBlockName(s32 index, const sead::SafeString& name) {
    mUniformBlockLocations[index].setName(name);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mUniformBlockLocations[index].setName(name);
}

void ShaderProgram::createShaderStorageBlock(s32 num, sead::Heap* heap) {
    mShaderStorageBlockLocations.tryAllocBuffer(num, heap);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mShaderStorageBlockLocations.tryAllocBuffer(num, heap);
}

void ShaderProgram::setShaderStorageBlockName(s32 index, const sead::SafeString& name) {
    mShaderStorageBlockLocations[index].setName(name);
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mShaderStorageBlockLocations[index].setName(name);
}

const Shader& ShaderProgram::getShader(ShaderType type) const {
    const Shader* shader = nullptr;
    switch (type) {
    case cShaderType_Vertex:
        shader = &mVertexShader;
        break;
    case cShaderType_Fragment:
        shader = &mFragmentShader;
        break;
    case cShaderType_Geometry:
        shader = &mGeometryShader;
        break;
    case cShaderType_Compute:
        shader = &mComputeShader;
        break;
    default:
        break;
    }
    return *shader;
}

Shader* ShaderProgram::getShader(ShaderType type) {
    switch (type) {
    case cShaderType_Vertex:
        return &mVertexShader;
    case cShaderType_Fragment:
        return &mFragmentShader;
    case cShaderType_Geometry:
        return &mGeometryShader;
    case cShaderType_Compute:
        return &mComputeShader;
    default:
        return nullptr;
    }
}

// NON_MATCHING: the loop counter and the element pointer are updated in the opposite order;
// the searched locations are identical.
void ShaderProgram::updateLocation() const {
    for (UniformLocation& location : mUniformLocations)
        location.search(*this);
    for (UniformBlockLocation& location : mUniformBlockLocations)
        location.search(*this);
    for (ShaderStorageBlockLocation& location : mShaderStorageBlockLocations)
        location.search(*this);
    for (AttributeLocation& location : mAttributeLocations)
        location.search(*this);
    for (SamplerLocation& location : mSamplerLocations)
        location.search(*this);
    for (ImageLocation& location : mImageLocations)
        location.search(*this);
}

void ShaderProgram::reserveSetUpAllVariation() {
    mVariationBuffer->mVariationBuffer.mProgram->mFlags |= 2;
    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations)
        variation.mFlags |= 2;
}

// NON_MATCHING: the symbol search and stage loops use different registers and counter widths, the
// NVN program calls are scheduled differently and the ShaderProgramEdit callback is reached through
// a base sub-object; the searched register uniform block index and the assembled shader stages are
// identical.
bool ShaderProgram::forceValidate_(bool param) const {
    const bool wasValid = mFlags & 1;
    setUpForVariation_();

    static const u32 cStageBit[cShaderType_Num] = {
        NVN_SHADER_STAGE_VERTEX_BIT,
        NVN_SHADER_STAGE_FRAGMENT_BIT,
        NVN_SHADER_STAGE_GEOMETRY_BIT,
        NVN_SHADER_STAGE_COMPUTE_BIT,
    };

#pragma clang loop unroll(disable)
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        const ShaderBinaryData* binary = reinterpret_cast<const ShaderBinaryData*>(
            getShader(static_cast<ShaderType>(i)).getShaderBinary());
        if (!binary)
            continue;

        const char* registerName = ShaderCompileInfo::getRegitserUniformBlockName().cstr();
        for (u32 j = 0; j < binary->mNumUniformBlocks; ++j) {
            if (strcmp(binary->mUniformBlocks[j].mName, registerName) == 0) {
                mVariationBuffer->mVariationBuffer.mRegisterUniformBlockIndex =
                    binary->mUniformBlocks[j].mIndex;
                break;
            }
        }
    }

    if (wasValid) {
        pfnc_nvnProgramFinalize(&mNVNprogram);
        mFlags &= ~1;
    }

    pfnc_nvnProgramInitialize(&mNVNprogram, driver::GraphicsDriverMgr::instance()->getNVNDevice());

    NVNshaderData shaderData[cShaderType_Num];
    s32 numStages = 0;
    u16 stageFlag = 0;
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        const ShaderBinaryData* binary = reinterpret_cast<const ShaderBinaryData*>(
            getShader(static_cast<ShaderType>(i)).getShaderBinary());
        if (!binary)
            continue;

        shaderData[numStages].data = binary->mCodeOffset + reinterpret_cast<u64>(mNVNprogramPtr);
        shaderData[numStages].control = binary->mControl;
        ++numStages;
        stageFlag |= static_cast<u16>(cStageBit[i]);
    }

    if (pfnc_nvnProgramSetShaders(&mNVNprogram, numStages, shaderData)) {
        mFlags |= 1;
        mNVNprogramFlag = stageFlag;
    }

    mFlags &= ~2;

    if (mFlags & 1)
        updateLocation();

    if (mVariationBuffer->mVariationBuffer.mShaderProgramEdit)
        mVariationBuffer->mVariationBuffer.mShaderProgramEdit->update(
            const_cast<ShaderProgram*>(this));

    return false;
}

bool ShaderProgram::hasStage(ShaderType type) const {
    validate_();

    static const u32 cStageBit[cShaderType_Num] = {
        NVN_SHADER_STAGE_VERTEX_BIT,
        NVN_SHADER_STAGE_FRAGMENT_BIT,
        NVN_SHADER_STAGE_GEOMETRY_BIT,
        NVN_SHADER_STAGE_COMPUTE_BIT,
    };
    return (mNVNprogramFlag & cStageBit[type]) != 0;
}

bool ShaderProgram::validate_() const {
    if (mFlags & 2) {
        sead::CriticalSection& criticalSection = driver::NVNMgr::instance()->mCriticalSection;
        criticalSection.lock();
        if (mFlags & 2)
            forceValidate_(false);
        criticalSection.unlock();
    }
    return false;
}

// NON_MATCHING: the register uniform block fields are reloaded and the uniform buffer binds are
// scheduled in a different order; the bound stages and addresses are identical.
void ShaderProgram::activate(DrawContext* drawContext, bool param) const {
    validate_();

    if (!(mFlags & 1))
        return;

    const u32 shaderMode = mVariationBuffer->mVariationBuffer.mNumShaderTypes;
    if (drawContext->mShaderMode != shaderMode || drawContext->mForceShaderModeChange)
        drawContext->changeShaderMode(static_cast<ShaderMode>(shaderMode),
                                      static_cast<ShaderOptimizeType>(0));

    NVNcommandBuffer* commandBuffer = drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    nvnCommandBufferBindProgram(commandBuffer, &mNVNprogram, 0x3f);

    if (mVariationBuffer->mVariationBuffer.mRegisterUniformBlockIndex < 1)
        return;

    for (s32 i = 0; i < cShaderType_Num; ++i) {
        detail::DynamicUniformBlock* dynamicUniformBlock = detail::DynamicUniformBlock::instance();
        nvnCommandBufferBindUniformBuffer(
            commandBuffer, driver::NVNMgr::getNVNshaderStage(static_cast<ShaderType>(i)), 0,
            dynamicUniformBlock->getRegisterUniformBlockAddress(),
            dynamicUniformBlock->getRegisterUniformBlock().getMemoryBufferSize());
    }
}

// NON_MATCHING: the macro arrays are placed at different stack offsets and the loop registers are
// allocated differently; the built variation strings are identical.
void ShaderProgram::setUpForVariation_() const {
    const s32 numMacros = mVariationBuffer->mVariationBuffer.mMacros.getSize();
    const char* names[32];
    const char* values[32];

    if (numMacros != 0) {
        s32 variationIndex = mVariationIndex;
        const VariationBuffer::Macro* macro =
            mVariationBuffer->mVariationBuffer.mMacros.getBufferPtr();
        const char** name = names;
        const char** value = values;
        for (s32 i = 0; i < numMacros; ++i, ++macro, ++name, ++value) {
            s32 index = variationIndex / macro->mVariationNum;
            *name = macro->mName.cstr();
            *value = macro->mValues[index].cstr();
            variationIndex -= macro->mVariationNum * index;
        }
    }

    ShaderProgram* program = mVariationBuffer->mVariationBuffer.mProgram;
    if (numMacros >= 1) {
        ShaderCompileInfo* info = program->mVertexShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            const char** name = names;
            const char** value = values;
            for (s32 i = 0; i < numMacros; ++i, ++name, ++value)
                info->pushBackVariation(*name, *value);
            mVertexShader.mCompileInfo = info;
        }

        info = program->mFragmentShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            const char** name = names;
            const char** value = values;
            for (s32 i = 0; i < numMacros; ++i, ++name, ++value)
                info->pushBackVariation(*name, *value);
            mFragmentShader.mCompileInfo = info;
        }

        info = program->mGeometryShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            const char** name = names;
            const char** value = values;
            for (s32 i = 0; i < numMacros; ++i, ++name, ++value)
                info->pushBackVariation(*name, *value);
            mGeometryShader.mCompileInfo = info;
        }

        info = program->mComputeShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            const char** name = names;
            const char** value = values;
            for (s32 i = 0; i < numMacros; ++i, ++name, ++value)
                info->pushBackVariation(*name, *value);
            mComputeShader.mCompileInfo = info;
        }
    } else {
        ShaderCompileInfo* info = program->mVertexShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            mVertexShader.mCompileInfo = info;
        }

        info = program->mFragmentShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            mFragmentShader.mCompileInfo = info;
        }

        info = program->mGeometryShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            mGeometryShader.mCompileInfo = info;
        }

        info = program->mComputeShader.mCompileInfo;
        if (info) {
            info->clearVariation();
            mComputeShader.mCompileInfo = info;
        }
    }
}

s32 ShaderProgram::setUpAllVariation(bool param) {
    ShaderProgram* program = mVariationBuffer->mVariationBuffer.mProgram;
    if (param)
        program->forceValidate_(false);
    else
        program->validate_();

    for (ShaderProgram& variation : mVariationBuffer->mVariationBuffer.mVariations) {
        if (param)
            variation.forceValidate_(false);
        else
            variation.validate_();
    }

    return false;
}

void ShaderProgram::dispatchCompute(DrawContext* drawContext, s32 numGroupsX, s32 numGroupsY,
                                    s32 numGroupsZ) const {
    NVNcommandBuffer* commandBuffer = drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    nvnCommandBufferDispatchCompute(commandBuffer, numGroupsX, numGroupsY, numGroupsZ);
}

// NON_MATCHING: the address computation, the command buffer load and the dispatch are scheduled
// differently and a commutative addition has its operands swapped; the dispatched address is the
// same.
void ShaderProgram::dispatchComputeIndirect(DrawContext* drawContext,
                                            const ShaderStorageBlock& block, s32 index,
                                            s64 offset) const {
    NVNbufferAddress address = nvnBufferGetAddress(block.getBufferObj());
    u32 blockOffset = block.mStride * (block.mViewIndex * block.mViewStride + index);
    NVNcommandBuffer* commandBuffer = drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    nvnCommandBufferDispatchComputeIndirect(commandBuffer, address + offset + blockOffset);
}

ShaderProgram::VariationBuffer::~VariationBuffer() {
    mVariations.freeBuffer();

    for (Macro& macro : mMacros)
        macro.mValues.freeBuffer();

    mMacros.freeBuffer();
}

// NON_MATCHING: identical loops and operations; only the register allocation of the macro stride
// accumulation loop differs (the induction variables are held in different registers).
void ShaderProgram::VariationBuffer::create(sead::Heap* heap) {
    const s32 num_macros = mMacros.getSize();
    if (num_macros != 0) {
        s32 num_programs = 1;
        for (s32 i = 0; i < num_macros; ++i) {
#pragma clang loop unroll(disable)
            for (s32 j = i + 1; j < num_macros; ++j)
                mMacros(i).mVariationNum *= mMacros[j].mValues.getSize();

            num_programs *= mMacros(i).mValues.getSize();
        }

        if (num_programs > 1)
            mVariations.tryAllocBuffer(num_programs - 1, heap);
    }

    s32 index = 0;
    for (ShaderProgram& program : mVariations) {
        VariationBufferHolder* holder = mProgram->mVariationBuffer;
        program.mVariationIndex = ++index;
        program.mVariationBuffer = holder;
        program.mShaderDisplayList.setDisplayName(holder->mName.cstr());
    }
}

// NON_MATCHING: the same operations in the same order; only the stack frame layout, register
// allocation and instruction scheduling differ (the macro stride is reused instead of reloaded).
s32 ShaderProgram::VariationBuffer::searchShaderProgramIndex(s32 num_names,
                                                             const char* const* names,
                                                             const char* const* values,
                                                             s32 index) const {
    // Number of macros a variation buffer can hold. The caller guarantees that the macro
    // count never exceeds this value.
    constexpr s32 cMaxMacroNum = 32;

    const s32 num_macros = mMacros.getSize();
    s32 indices[cMaxMacroNum];

    if (index == -1) {
        for (s32 i = 0; i < num_macros; ++i)
            indices[i] = 0;
    } else {
        for (s32 i = 0; i < num_macros; ++i) {
            indices[i] = index / mMacros(i).mVariationNum;
            index -= mMacros(i).mVariationNum * indices[i];
        }
    }

    for (s32 i = 0; i < num_macros; ++i) {
        for (s32 j = 0; j < num_names; ++j) {
            if (mMacros(i).mName == names[j]) {
                for (s32 k = 0; k < mMacros(i).mValues.getSize(); ++k) {
                    if (mMacros(i).mValues[k] == values[j]) {
                        indices[i] = k;
                        break;
                    }
                }
                break;
            }
        }
    }

    s32 result = 0;
    for (s32 i = 0; i < num_macros; ++i)
        result += indices[i] * mMacros(i).mVariationNum;
    return result;
}

}  // namespace agl
