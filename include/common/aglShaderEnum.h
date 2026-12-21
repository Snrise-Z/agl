#pragma once

#include <basis/seadTypes.h>

namespace agl {

// No idea which headers these are actually supposed to go in

enum ShaderType {
    cShaderType_Vertex,
    cShaderType_Fragment,
    cShaderType_Geometry,
#ifdef SWITCH
    cShaderType_Compute,
#endif
    cShaderType_Num
};

// The symbols of a shader program resource: the uniform blocks of the program, each with the
// uniforms it declares.
enum ShaderSymbolType {
    cShaderSymbolType_UniformBlock,
    cShaderSymbolType_Num,
};

enum ShaderMode : u8 {
    cShaderMode_UniformRegister,
    cShaderMode_UniformBlock,
    cShaderMode_GeometryShader,
    cShaderMode_Invalid
};

}  // namespace agl
