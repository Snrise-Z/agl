#include "common/aglShaderCompileInfo.h"

namespace agl {

namespace {

// Name of the macro that marks a uniform block as registered in a compiled shader.
const sead::SafeString cRegisterUniformBlockName("RegisterUBO");

}  // namespace

ShaderCompileInfo::ShaderCompileInfo() {}

ShaderCompileInfo::~ShaderCompileInfo() {
    if (mMacroNames.isBufferReady()) {
        mMacroNames.freeBuffer();
        mMacroValues.freeBuffer();
    }

    if (mVariationNames.isBufferReady()) {
        mVariationNames.freeBuffer();
        mVariationValues.freeBuffer();
    }
}

const sead::SafeString& ShaderCompileInfo::getRegitserUniformBlockName() {
    return cRegisterUniformBlockName;
}

void ShaderCompileInfo::create(s32 numMacros, s32 numVariations, sead::Heap* heap) {
    if (numMacros >= 1) {
        mMacroNames.allocBuffer(numMacros, heap, 8);
        mMacroValues.allocBuffer(numMacros, heap, 8);
    }

    if (numVariations >= 1) {
        mVariationNames.allocBuffer(numVariations, heap, 8);
        mVariationValues.allocBuffer(numVariations, heap, 8);
    }
}

void ShaderCompileInfo::clearVariation() {
    mVariationNames.clear();
    mVariationValues.clear();
}

void ShaderCompileInfo::pushBackVariation(const char* name, const char* value) {
    mVariationNames.pushBack(name);
    mVariationValues.pushBack(value);
}

}  // namespace agl
