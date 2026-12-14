#pragma once

#include <prim/seadNamable.h>

#include "common/aglShaderLocation.h"

namespace agl {
class ShaderProgram;

class ImageLocation : public ShaderLocation, public sead::INamable {
public:
    ImageLocation() : sead::INamable("Undefined") {}

    void search(const ShaderProgram&);
};

}  // namespace agl
