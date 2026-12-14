#pragma once

#include <prim/seadNamable.h>

#include "common/aglShaderLocation.h"

namespace agl {
class ShaderProgram;

class SamplerLocation : public ShaderLocation, public sead::INamable {
public:
    SamplerLocation() : sead::INamable("Undefined") {}

    void search(const ShaderProgram&);
};

}  // namespace agl
