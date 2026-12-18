#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <gfx/seadFrameBuffer.h>
#include <math/seadBoundBox.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"

namespace sead {
class DisplayBuffer;
class DrawContext;
class Viewport;
}  // namespace sead

namespace agl {

class DrawContext;
class RenderTargetColor;
class RenderTargetDepth;

/// Whether a display buffer is copied into with an explicit sRGB texture view, so the render
/// buffer's linear color values are converted when they are written to the display. The system
/// task sets this from its configuration.
extern bool sIsSRGBDisplay;

class RenderBuffer : public sead::FrameBuffer {
    SEAD_RTTI_OVERRIDE(RenderBuffer, sead::FrameBuffer)
public:
    RenderBuffer();
    RenderBuffer(const sead::Vector2f& virtual_size, const sead::BoundBox2f& physical_area);
    RenderBuffer(const sead::Vector2f& virtual_size, f32 physical_x, f32 physical_y, f32 physical_w,
                 f32 physical_h);
    ~RenderBuffer() override;

    void copyToDisplayBuffer(sead::DrawContext* draw_context,
                             const sead::DisplayBuffer* display_buffer) const override;
    void clear(sead::DrawContext* draw_context, u32 clr_flag, const sead::Color4f& color, f32 depth,
               u32 stencil) const override;
    void bindImpl_(sead::DrawContext* draw_context) const override;

    void clear(DrawContext* draw_context, u32 color_target, u32 clr_flag,
               const sead::Color4f& color, f32 depth, u32 stencil) const;
    void fastClear(DrawContext* draw_context, u32 color_target, u32 clr_flag,
                   const sead::Color4f& color, f32 depth, u32 stencil,
                   const sead::Viewport& viewport, bool) const;

    RenderTargetColor* getRenderTargetColor(s32 index) const { return mRenderTargetColor[index]; }
    RenderTargetDepth* getRenderTargetDepth() const { return mRenderTargetDepth; }
    void setRenderTargetColor(s32 index, RenderTargetColor* color) {
        mRenderTargetColor[index] = color;
    }
    void setRenderTargetDepth(RenderTargetDepth* depth) { mRenderTargetDepth = depth; }

    void initialize_();
    void setRenderTargetColorNullAll();
    void adjustPhysicalAreaAndVirtualSizeFromColorTarget(u32 color_index);
    void invalidateGPUCache(DrawContext* draw_context) const;
    void bind_(DrawContext* draw_context, u16 bitmap) const;
    void drawFlipYGL_(DrawContext* draw_context, bool flip_x, bool flip_y) const;

private:
    RenderTargetColor* mRenderTargetColor[8];
    RenderTargetDepth* mRenderTargetDepth;
};

KSYS_CHECK_SIZE_NX150(RenderBuffer, 0x68);

}  // namespace agl
