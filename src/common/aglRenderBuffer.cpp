#include "common/aglRenderBuffer.h"

#include <cstring>

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/nin/seadDisplayBufferNvn.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadBoundBox.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglDrawContext.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureEnum.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "driver/aglNVNMgr.h"
#include "utility/aglImageFilter2D.h"

namespace agl {

bool sIsSRGBDisplay = false;

// NON_MATCHING: the pointer to the region being cleared is advanced as part of the store that
// writes the class vtable instead of by a separate update, so the routine is one step shorter; the
// logic is identical.
RenderBuffer::RenderBuffer()
    : sead::FrameBuffer(sead::Vector2f(1.0f, 1.0f), 0.0f, 0.0f, 1.0f, 1.0f) {
    memset(mRenderTargetColor, 0, sizeof(mRenderTargetColor) + sizeof(mRenderTargetDepth));
}

RenderBuffer::RenderBuffer(const sead::Vector2f& virtual_size,
                           const sead::BoundBox2f& physical_area)
    : sead::FrameBuffer(virtual_size, physical_area) {
    memset(mRenderTargetColor, 0, sizeof(mRenderTargetColor) + sizeof(mRenderTargetDepth));
}

RenderBuffer::~RenderBuffer() {}

void RenderBuffer::setRenderTargetColorNullAll() {
    for (s32 i = 0; i < 8; i++)
        mRenderTargetColor[i] = nullptr;
}

void RenderBuffer::adjustPhysicalAreaAndVirtualSizeFromColorTarget(u32 color_index) {
    RenderTargetColor* color = getRenderTargetColor(color_index);

    const u32 mip_level = color->getMipLevel();
    const f32 width =
        static_cast<f32>(static_cast<u32>(sead::Mathi::max(color->getWidth() >> mip_level, 1)));
    const f32 height = static_cast<f32>(static_cast<u32>(
        sead::Mathi::max(color->getMinHeight_(), color->getHeight() >> mip_level)));

    setPhysicalArea(sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width, height)));
    setVirtualSize(sead::Vector2f(width, height));
}

void RenderBuffer::invalidateGPUCache(DrawContext* draw_context) const {
    for (s32 i = 0; i < 8; i++) {
        if (RenderTargetColor* color = mRenderTargetColor[i])
            color->invalidateGPUCache(draw_context);
    }

    if (mRenderTargetDepth != nullptr)
        mRenderTargetDepth->invalidateGPUCache(draw_context);
}

// The GL driver flips the Y axis by drawing a quad; on NVN the flip is applied when the render
// buffer is bound, so this is a no-op.
void RenderBuffer::drawFlipYGL_(DrawContext*, bool, bool) const {}

// NON_MATCHING: the loop counter is kept as a 32-bit signed value that is widened for the array
// accesses and narrowed on every increment, the local arrays are zeroed with stores instead of
// memset, and the local slots are laid out differently; the logic is identical.
void RenderBuffer::bind_(DrawContext* draw_context, u16 bitmap) const {
    draw_context->setBoundRenderBuffer(this);

    const NVNtexture* color_targets[8] = {};
    const NVNtexture* depth_target = nullptr;
    const NVNtextureView* color_views[8] = {};
    const NVNtextureView* depth_view = nullptr;
    NVNtextureView view_storage[8];

    u32 color_target_num = 0;
    for (s32 i = 0; i < 8; i++) {
        RenderTargetColor* color = getRenderTargetColor(i);
        if (color == nullptr)
            continue;

        driver::NVNMgr::instance()->clearCompressedFrameBufferColor(draw_context, *color);
        color_targets[i] = reinterpret_cast<const NVNtexture*>(&color->mTexture);
        color->applyPendingRegs_();
        color_views[i] = &color->mTextureView;

        if (bitmap & (1 << i)) {
            view_storage[i] = color->mTextureView;
            if (color->getTextureFormat() == TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm)
                nvnTextureViewSetFormat(&view_storage[i], NVN_FORMAT_RGBA8_SRGB);
            color_views[i] = &view_storage[i];
        }

        color_target_num = i + 1;
    }

    RenderTargetDepth* depth = mRenderTargetDepth;
    if (depth != nullptr) {
        depth_target = reinterpret_cast<const NVNtexture*>(&depth->mTexture);
        depth->applyPendingRegs_();
        depth_view = &depth->mTextureView;
        driver::NVNMgr::instance()->clearCompressedFrameBufferDepth(draw_context, *depth);
    }

    nvnCommandBufferSetRenderTargets(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                     color_target_num, color_targets, color_views, depth_target,
                                     depth_view);
}

void RenderBuffer::bindImpl_(sead::DrawContext* draw_context) const {
    bind_(sead::DynamicCast<agl::DrawContext>(draw_context), 0);
}

// NON_MATCHING: the two pointer arguments are held in the other callee-saved registers and the
// local frame buffer's destructor is called out of line; the logic is identical.
void RenderBuffer::copyToDisplayBuffer(sead::DrawContext* sead_draw_context,
                                       const sead::DisplayBuffer* display_buffer) const {
    DrawContext draw_context;
    draw_context.getCommandBuffer()->ToData()->pNvnCommandBuffer =
        sead_draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;

    RenderTargetColor* color = mRenderTargetColor[0];
    color->invalidateGPUCache(&draw_context);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(&draw_context);

    const sead::DisplayBufferNvn* display_buffer_nvn =
        static_cast<const sead::DisplayBufferNvn*>(display_buffer);

    s32 crop_x;
    s32 crop_y;
    s32 crop_w;
    s32 crop_h;
    display_buffer_nvn->getWindowCrop(&crop_x, &crop_y, &crop_w, &crop_h);

    const u32 width = color->getWidth() > 1 ? color->getWidth() : 1;
    const u32 height = static_cast<u32>(
        sead::Mathi::max(color->getMinHeight_(), static_cast<s32>(color->getHeight())));

    sead::LogicalFrameBuffer frame_buffer(
        sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)),
        sead::BoundBox2f(static_cast<f32>(crop_x), static_cast<f32>(crop_y),
                         static_cast<f32>(crop_w), static_cast<f32>(crop_h)));

    sead::Viewport viewport(frame_buffer);
    viewport.apply(&draw_context, frame_buffer);

    NVNtextureView view;
    nvnTextureViewSetDefaults(&view);
    nvnTextureViewSetFormat(&view, NVN_FORMAT_RGBA8_SRGB);

    const NVNtexture* color_targets[] = {display_buffer_nvn->getTexture()};
    const NVNtextureView* color_views[] = {&view};
    nvnCommandBufferSetRenderTargets(draw_context.getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                     1, color_targets, sIsSRGBDisplay ? color_views : nullptr,
                                     nullptr, nullptr);

    TextureSampler texture_sampler(*color);
    utl::ImageFilter2D::drawTexture(&draw_context, texture_sampler, viewport, sead::Vector2f::ones,
                                    sead::Vector2f::zero);
}

// NON_MATCHING: in the inlined tail call setup, the independent argument move and the callee-saved
// restores are scheduled in a different order; the logic is identical.
void RenderBuffer::clear(sead::DrawContext* draw_context, u32 clr_flag, const sead::Color4f& color,
                         f32 depth, u32 stencil) const {
    clear(sead::DynamicCast<agl::DrawContext>(draw_context), 0, clr_flag, color, depth, stencil);
}

// NON_MATCHING: in the tail call setup, the independent argument moves, function pointer load and
// callee-saved restores are scheduled in a different order; the logic is identical.
void RenderBuffer::clear(DrawContext* draw_context, u32 color_target, u32 clr_flag,
                         const sead::Color4f& color, f32 depth, u32 stencil) const {
    if (clr_flag == 0)
        return;

    if (clr_flag & sead::FrameBuffer::cColor)
        nvnCommandBufferClearColor(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                   color_target, reinterpret_cast<const float*>(&color), 0xf);

    if ((clr_flag & (sead::FrameBuffer::cDepth | sead::FrameBuffer::cStencil)) == 0)
        return;
    if (mRenderTargetDepth == nullptr)
        return;

    nvnCommandBufferClearDepthStencil(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                      depth, static_cast<NVNboolean>((clr_flag >> 1) & 1), stencil,
                                      (clr_flag & sead::FrameBuffer::cStencil) ? 0xff : 0);
}

// NON_MATCHING: the counter of the loop over the color targets is kept as a 32-bit signed value
// that is widened for every array access and narrowed on every increment, and the saved registers
// are restored in a different order; the logic is identical.
void RenderBuffer::fastClear(DrawContext* draw_context, u32 color_target, u32 clr_flag,
                             const sead::Color4f& color, f32 depth, u32 stencil,
                             const sead::Viewport& viewport, bool) const {
    if (getRenderTargetColor(color_target) == nullptr)
        clr_flag &= ~sead::FrameBuffer::cColor;
    if (mRenderTargetDepth == nullptr)
        clr_flag &= ~(sead::FrameBuffer::cDepth | sead::FrameBuffer::cStencil);
    if (clr_flag == 0)
        return;

    for (u32 i = 0; i < 8; i++) {
        if (RenderTargetColor* target = getRenderTargetColor(i))
            target->applyPendingRegs_();
    }
    if (mRenderTargetDepth != nullptr)
        mRenderTargetDepth->applyPendingRegs_();

    viewport.apply(draw_context, *this);

    if (clr_flag & sead::FrameBuffer::cColor)
        nvnCommandBufferClearColor(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                   color_target, reinterpret_cast<const float*>(&color), 0xf);

    if ((clr_flag & (sead::FrameBuffer::cDepth | sead::FrameBuffer::cStencil)) == 0)
        return;
    if (mRenderTargetDepth == nullptr)
        return;

    nvnCommandBufferClearDepthStencil(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                      depth, static_cast<NVNboolean>((clr_flag >> 1) & 1), stencil,
                                      (clr_flag & sead::FrameBuffer::cStencil) ? 0xff : 0);
}

}  // namespace agl
