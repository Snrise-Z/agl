#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <gfx/seadGraphics.h>

namespace agl {

/// A view of sead::GraphicsContext that names the fields agl writes directly.
///
/// The decompiled sead header keeps the members of GraphicsContext private and only exposes a
/// handful of setters, so the states it has no setter for are written through this
/// layout-compatible mirror (gsys::GraphicsContextFields in lib/gsys is the same view of the
/// class).
struct GraphicsContextFields {
    struct BlendTarget {
        sead::Graphics::BlendFactor sourceColorFactor;       // 0x00
        sead::Graphics::BlendFactor sourceAlphaFactor;       // 0x01
        sead::Graphics::BlendFactor destinationColorFactor;  // 0x02
        sead::Graphics::BlendFactor destinationAlphaFactor;  // 0x03
        sead::Graphics::BlendEquation colorEquation;         // 0x04
        sead::Graphics::BlendEquation alphaEquation;         // 0x05
    };

    bool mDepthTestEnable;                     // 0x00
    bool mDepthWriteEnable;                    // 0x01
    bool mAlphaTestEnable;                     // 0x02
    bool mStencilTestEnable;                   // 0x03
    u32 mBlendEnableMask;                      // 0x04
    sead::Color4f mBlendColor;                 // 0x08
    f32 mAlphaTestRefValue;                    // 0x18
    u32 mColorMask;                            // 0x1c
    u32 mStencilRef;                           // 0x20
    u32 mStencilValueMask;                     // 0x24
    BlendTarget mBlendTargets[8];              // 0x28
    f32 mPolygonOffsetFactor;                  // 0x58
    f32 mPolygonOffsetUnits;                   // 0x5c
    f32 mPolygonOffsetClamp;                   // 0x60
    sead::Graphics::DepthFunc mDepthFunc;      // 0x64
    sead::Graphics::CullingMode mCullingMode;  // 0x65
    sead::Graphics::AlphaFunc mAlphaTestFunc;  // 0x66
    u8 _67[6];                                 // 0x67
    u8 mPolygonOffsetFillEnable;               // 0x6d
    u8 _6e[0xa];                               // 0x6e
};
static_assert(sizeof(GraphicsContextFields) >= 0x78);

}  // namespace agl
