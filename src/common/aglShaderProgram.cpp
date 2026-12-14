#include "common/aglShaderProgram.h"

#include <basis/seadNew.h>
#include <heap/seadHeap.h>

#include "common/aglDrawContext.h"
#include "common/aglShaderCompileInfo.h"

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
    mVariationBuffer->mVariationBuffer.mMacroDefault = nullptr;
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
    buffer.mMacroDefault = reinterpret_cast<const ResShaderMacroArrayData*>(
        reinterpret_cast<uintptr_t>(res.getResShaderVariationDefaultArray().ptr()) +
        res.getResShaderVariationDefaultArray().ref().mSize);

    if (!buffer.mMacroDefault || buffer.mMacroDefault->mNum == 0)
        return;

    ResShaderMacroArray macros(buffer.mMacroDefault);
    for (ResShaderMacroArray::constIterator it = macros.constBegin(); it != macros.constEnd();
         ++it) {
        ResShaderMacro macro(&*it);
        if (ShaderCompileInfo::getRegitserUniformBlockName() == macro.getName())
            buffer.mRegisterUniformBlockIndex = macro.ref().mNameLen;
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
