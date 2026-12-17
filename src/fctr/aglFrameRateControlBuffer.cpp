#include "fctr/aglFrameRateControlBuffer.h"

#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <heap/seadHeap.h>
#include <math/seadBoundBox.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include "common/aglDrawContext.h"
#include "common/aglTextureEnum.h"
#include "detail/aglRootNode.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"

namespace agl::fctr {

FrameRateControlBuffer::FrameRateControlBuffer() {
    detail::RootNode::setNodeMeta(this, "Icon=CLOCK");
}

FrameRateControlBuffer::~FrameRateControlBuffer() {
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();
    for (Frame& frame : mFrames) {
        if (frame.mpTextureData != nullptr)
            allocator->free(frame.mpTextureData);
    }

    mFrames.freeBuffer();
}

void FrameRateControlBuffer::initialize(s32 num, sead::Heap* heap, sead::Heap* debug_heap) {
    mFrames.tryAllocBuffer(num, heap);

    for (Frame& frame : mFrames) {
        frame.mpTextureData = nullptr;
        frame.mRenderBuffer.setRenderTargetColor(0, &frame.mRenderTargetColor);
        frame.mState = State::cState_Unused;
        frame.mFrameIndex = -1;
    }

    mDebugTexturePage.setUp(num, sead::SafeString(sead::SafeString::cEmptyString), debug_heap);
}

void FrameRateControlBuffer::update(agl::DrawContext* draw_context, s32 index,
                                    const agl::RenderBuffer& render_buffer,
                                    const sead::Viewport& viewport) {
    Frame& frame = mFrames[index];
    if (frame.mState == State::cState_UseBuffer) {
        sead::GraphicsContext graphics_context;
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setBlendEnable(0, false);
        graphics_context.apply(draw_context);

        render_buffer.bind(draw_context);

        sead::Vector2f size;
        viewport.getOnFrameBufferSize(&size, render_buffer);
        sead::Vector2f pos;
        viewport.getOnFrameBufferPos(&pos, render_buffer);

        viewport.apply(draw_context, render_buffer);

        sead::Viewport full_viewport;
        full_viewport.set(sead::Vector2f::zero, size);

        utl::ImageFilter2D::drawTexture(draw_context, frame.mTextureSampler, full_viewport,
                                        sead::Vector2f::ones, sead::Vector2f::zero);
    } else if (frame.mpTextureData != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(frame.mpTextureData);
        frame.mpTextureData = nullptr;
    }
}

}  // namespace agl::fctr
