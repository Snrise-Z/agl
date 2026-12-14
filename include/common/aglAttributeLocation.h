#pragma once

#include <prim/seadNamable.h>

#include "common/aglShaderLocation.h"

namespace agl {
class ShaderProgram;

class AttributeLocation : public ShaderLocation, public sead::INamable {
public:
    AttributeLocation() : sead::INamable("Undefined") {}

    void search(const ShaderProgram&);
};

}  // namespace agl
