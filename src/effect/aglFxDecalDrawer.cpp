#include "effect/aglFxDecalDrawer.h"

#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

#include "common/aglDrawContext.h"
#include "common/aglTextureData.h"
#include "detail/aglRootNode.h"
#include "effect/aglFxDecalBase.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::fx {

DecalDrawer::DecalDrawer()
    : IParameterIO("agldecd", 0), mEnable(true, "is_enable", "有効", &mParamObj),
      mResolutionMode(cResolutionMode_Full, "resolutionMode", "バッファ解像度", &mParamObj) {
    addObj(&mParamObj, "DecalDrawer");
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mEnable = true;
}

DecalDrawer::~DecalDrawer() {
    mContexts.freeBuffer();
    mDebugTexturePage.cleanUp();
}

void DecalDrawer::initialize(s32 num, sead::Heap* heap) {
    mContexts.tryAllocBuffer(num, heap, 8);

    Context* contexts = mContexts.getBufferPtr();
    const s32 context_num = mContexts.size();
    for (s32 i = 0; i != context_num; ++i) {
        Context& context = contexts[i];
        context.mSamplers[0].mSamplerObject.mMagFilter = 0;
        context.mSamplers[0].mSamplerObject.mMinFilter = 0;
        context.mSamplers[0].mSamplerObject.mMipFilter = 0;
        context.mSamplers[0].setDirtyFlag(4);
        context.mTextureData = nullptr;
        context.mIsBufferCreated = false;
        context.mIsTextureReleased = false;
        context.mResolutionFlags = -1;
    }

    mDebugTexturePage.setUp(num, sead::SafeString("DecalDrawer"), heap);
}

void DecalDrawer::calcGPU(s32) const {}

void DecalDrawer::release(s32 index) const {
    Context& context = mContexts[index];

    if (context.mTextureData != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mTextureData);
        context.mTextureData = nullptr;
        context.mIsTextureReleased = true;
    }

    context.mIsBufferCreated = false;
}

void DecalDrawer::clearDecalBuffer(DrawContext* draw_context, s32 index) const {
    Context& context = mContexts[index];
    RenderTargetColor& render_target = context.mRenderTargetColor;

    render_target.applyTextureData(*context.mTextureData);
    context.mRenderBuffer.setRenderTargetColor(0, &render_target);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    context.mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor,
                                sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
}

// NON_MATCHING: the compiler copies the render target's view parameters one field at a time
// instead of combining the array slice, mip level and second flag byte into one 32-bit
// access and the two ZCull words into one 64-bit access, and the register allocation and the
// scheduling of the independent stores differ; the same state is copied and the same render
// buffer is set up.
void DecalDrawer::preDraw(DrawContext* draw_context, s32 index,
                          const RenderTargetDepth& depth) const {
    if (!mEnable.ref())
        return;

    Context& context = mContexts[index];
    const s32 mode = mResolutionMode.ref();

    u32 resolution_flags = 0;
    if (mode == cResolutionMode_Full)
        resolution_flags |= 1 << cResolutionMode_Full;
    if (mode == cResolutionMode_Half)
        resolution_flags |= 1 << cResolutionMode_Half;
    if (mode == cResolutionMode_Quarter)
        resolution_flags |= 1 << cResolutionMode_Quarter;

    if (context.mResolutionFlags != static_cast<s32>(resolution_flags)) {
        context.mResolutionFlags = static_cast<s32>(resolution_flags);
        context.mIsBufferCreated = false;
    }

    u32 width = sead::Mathu::max(static_cast<u32>(depth.getWidth()), 1u);
    const s32 min_height = depth.getMinHeight_();
    u32 height = min_height > depth.getHeight() ? min_height : depth.getHeight();
    if (mode == cResolutionMode_Quarter) {
        width >>= 2;
        height >>= 2;
    }

    if (!context.mIsBufferCreated) {
        if (context.mTextureData != nullptr) {
            utl::DynamicTextureAllocator::instance()->free(context.mTextureData);
            context.mTextureData = nullptr;
            context.mIsTextureReleased = true;
        }

        context.mIsBufferCreated = true;

        const f32 width_f = width;
        const f32 height_f = height;
        context.mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
        context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width_f, height_f);

        context.mTextureData = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("decal_drawer_buffer"),
            TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        context.mSamplers[1].applyTextureData(*context.mTextureData);
    }

    RenderTargetDepth* depth_target = nullptr;
    if (mode != cResolutionMode_Quarter) {
        context.mRenderTargetDepth.applyRenderTarget(depth);
        depth_target = &context.mRenderTargetDepth;
    }
    context.mRenderBuffer.setRenderTargetDepth(depth_target);

    const f32 width_f = width;
    const f32 height_f = height;
    context.mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width_f, height_f);

    context.mRenderTargetColor.applyTextureData(*context.mTextureData);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    clearDecalBuffer(draw_context, index);
}

// NON_MATCHING: the compiler copies the render target's view parameters one field at a time
// instead of combining the array slice, mip level and second flag byte into one 32-bit
// access and the two ZCull words into one 64-bit access, and the register allocation and the
// scheduling of the independent stores differ; the same state is copied and the same render
// buffer is set up.
void DecalDrawer::preDrawAo(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth,
                            const TextureData* ao_texture) const {
    if (!mEnable.ref())
        return;

    Context& context = mContexts[index];

    u32 ao_width = sead::Mathu::max(static_cast<u32>(ao_texture->getWidth()), 1u);
    const s32 ao_min_height = ao_texture->getMinHeight_();
    u32 ao_height =
        ao_min_height > ao_texture->getHeight() ? ao_min_height : ao_texture->getHeight();

    u32 depth_width = sead::Mathu::max(static_cast<u32>(depth.getWidth()), 1u);
    const s32 depth_min_height = depth.getMinHeight_();
    u32 depth_height = depth_min_height > depth.getHeight() ? depth_min_height : depth.getHeight();

    RenderTargetDepth* depth_target = nullptr;
    if (ao_width == depth_width && ao_height == depth_height) {
        context.mRenderTargetDepth.applyRenderTarget(depth);
        depth_target = &context.mRenderTargetDepth;
    }
    context.mRenderBuffer.setRenderTargetDepth(depth_target);

    const f32 width_f = ao_width;
    const f32 height_f = ao_height;
    context.mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width_f, height_f);

    context.mRenderTargetColor.applyTextureData(*ao_texture);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);
}

void DecalDrawer::postDrawAo(DrawContext*, s32, const TextureData*) const {}

void DecalDrawer::draw(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth,
                       const TextureData*, const TextureData* texture1, DecalBase* decal) const {
    if (!mEnable.ref())
        return;

    Context& context = mContexts[index];

    if (texture1 != nullptr)
        context.mSamplers[0].applyTextureData(*texture1);

    if (decal != nullptr)
        decal->draw(draw_context, index, depth, context.mSamplers[0],
                    static_cast<cResolutionMode>(mResolutionMode.ref()));
}

void DecalDrawer::postDraw(DrawContext*, s32) const {}

}  // namespace agl::fx
