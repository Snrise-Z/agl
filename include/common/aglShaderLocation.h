#pragma once

#include <basis/seadTypes.h>
#include <prim/seadNamable.h>

#include "common/aglShaderEnum.h"

namespace agl {
class ShaderProgram;

class ShaderLocation {
public:
    void setLocation(s32);
    void setLocation(ShaderType, s32);
    void setRegisterLocation(ShaderType, s32);

    s8 getLocation(ShaderType type) const { return mLocation[type]; }
    bool isValid() const { return mRawLocation != -1; }

protected:
    union {
        s32 mRawLocation = -1;  // no location until search() finds one
        s8 mLocation[cShaderType_Num];
        s16 mRegisterLocation[2];
    };
};

class UniformBlockLocation : public ShaderLocation, public sead::INamable {
public:
    UniformBlockLocation() : sead::INamable("Undefined") {}

    void search(const ShaderProgram&);
};

}  // namespace agl
