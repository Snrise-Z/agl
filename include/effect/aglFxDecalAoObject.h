#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"
#include "detail/aglUniformBlock.h"

namespace sead {
class Viewport;
}

namespace agl {

class DrawContext;
class RenderBuffer;

namespace fx {

/// One decal AO object: the decal primitive the AO decal manager adds to the decal buffer.
class DecalAoObject {
public:
    /// State bits of mFlags.
    enum Flag {
        /// The object takes part in the AO pass at all.
        Flag_Enable = 1 << 0,
        /// The object is in the manager's visible list for the current frame.
        Flag_Visible = 1 << 1,
        /// The object's decal primitive has to be added on the next calc.
        Flag_AddPrim = 1 << 2,
        /// The object also draws its debug representation.
        Flag_Debug = 1 << 3,
    };

    virtual ~DecalAoObject();
    /// Reflects the object's transform into its decal primitive.
    virtual void calc();
    /// Prepares the object's uniform block for its decal texture pass.
    virtual void preDraw();
    /// Draws the object's contribution into the decal texture through the given buffer.
    virtual void draw(agl::DrawContext* draw_context, agl::RenderBuffer& render_buffer,
                      const sead::Viewport& viewport) const;

    /// Draws the debug representation of the object.
    void drawDebug(agl::DrawContext* draw_context) const;

private:
    friend class DecalAoMgr;

    /* 0x08 */ u32 mFlags;
    /// The transform of the object.
    /* 0x0c */ sead::Matrix34f mMatrix;
    /// The half size of the decal the object adds.
    /* 0x3c */ sead::Vector3f mSize;
    /// The color of the decal the object adds.
    /* 0x48 */ sead::Color4f mColor;
    /// The slice of the AO texture the object is rendered into.
    /* 0x58 */ s32 mTextureIndex;
    /* 0x5c */ f32 mAlpha;
    /// The blur level the object's decal texture pass uses.
    /* 0x60 */ s32 mBlurLevel;
    /* 0x64 */ u8 _64[0x78 - 0x64];
    /* 0x78 */ agl::UniformBlock mUniformBlock;
};
KSYS_CHECK_SIZE_NX150(DecalAoObject, 0xf0);

}  // namespace fx
}  // namespace agl
