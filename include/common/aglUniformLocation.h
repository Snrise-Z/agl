#pragma once

#include <prim/seadNamable.h>
#include "common/aglShaderLocation.h"

namespace agl {

class DrawContext;
class ShaderProgram;

class UniformLocation : public ShaderLocation, public sead::INamable {
public:
    UniformLocation() : sead::INamable("Undefined") {}

    void search(const ShaderProgram&);
    void setUniformNVN(DrawContext*, u32, const void*) const;
};

}  // namespace agl
