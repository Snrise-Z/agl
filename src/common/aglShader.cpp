#include "common/aglShader.h"

#include "common/aglShaderEnum.h"

namespace agl {

Shader::Shader() : mShaderBinary(nullptr), mCompileInfo(nullptr), mShaderInfo(0) {}

// The original returns the raw shader mode value 4, which has no enumerator.
s32 Shader::getShaderMode() const {
    return 4;
}

s32 Shader::getRingItemSize() const {
    return 0;
}

void Shader::setBinary(const void* shaderBinary) {
    mShaderBinary = shaderBinary;
}

s32 VertexShader::getShaderType() const {
    return cShaderType_Vertex;
}

s32 FragmentShader::getShaderType() const {
    return cShaderType_Fragment;
}

s32 GeometryShader::getShaderType() const {
    return cShaderType_Geometry;
}

s32 ComputeShader::getShaderType() const {
    return cShaderType_Compute;
}

}  // namespace agl
