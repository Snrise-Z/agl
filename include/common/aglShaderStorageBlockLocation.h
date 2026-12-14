#pragma once

#include <prim/seadNamable.h>

#include "common/aglShaderLocation.h"

namespace agl {
class ShaderProgram;

class ShaderStorageBlockLocation : public ShaderLocation, public sead::INamable {
public:
    ShaderStorageBlockLocation() : sead::INamable("Undefined") {}

    void search(const ShaderProgram&);
};

}  // namespace agl
