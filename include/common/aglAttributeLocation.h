#pragma once

#include <prim/seadNamable.h>

#include "common/aglShaderLocation.h"

namespace agl {
class ShaderProgram;

class AttributeLocation : public ShaderLocation, public sead::INamable {
public:
    AttributeLocation() : sead::INamable("Undefined") {}
    AttributeLocation(const sead::SafeStringBase<char>& name, s32 location);

    void search(const ShaderProgram&);
};

}  // namespace agl
