#pragma once

#include <basis/seadTypes.h>
#include <math/seadMatrix.h>

#include "KingSystem/Utils/Types.h"

namespace agl {
class DrawContext;
}

namespace agl::fx {

/// One decal AO object: the decal primitive the AO decal manager adds to the decal buffer.
class DecalAoObject {
public:
    /// Draws the debug representation of the object.
    void drawDebug(agl::DrawContext* draw_context) const;

private:
    // The members up to the transform have not been decompiled yet.
    /* 0x00 */ u8 _0[8];
    /* 0x08 */ u32 _8;
    /// The transform of the object.
    /* 0x0c */ sead::Matrix34f mMatrix;
    // The members after the transform have not been decompiled yet.
    /* 0x3c */ u8 _3c[0x60 - 0x3c];
};
KSYS_CHECK_SIZE_NX150(DecalAoObject, 0x60);

}  // namespace agl::fx
