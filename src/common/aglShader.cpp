#include "common/aglShader.h"

#include "common/aglShaderEnum.h"

namespace agl {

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
