#include "common/aglRenderBuffer.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadViewport.h>

#include "common/aglDrawContext.h"
#include "common/aglRenderTarget.h"

namespace agl {

// The GL driver flips the Y axis by drawing a quad; on NVN the flip is applied when the render
// buffer is bound, so this is a no-op.
void RenderBuffer::drawFlipYGL_(DrawContext*, bool, bool) const {}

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
