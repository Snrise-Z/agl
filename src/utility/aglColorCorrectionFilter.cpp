#include "utility/aglColorCorrectionFilter.h"

#include <basis/seadNew.h>
#include <gfx/seadViewport.h>
#include <math/seadBoundBox.h>
#include <mc/seadCoreInfo.h>

#include "common/aglDrawContext.h"
#include "common/aglTextureData.h"
#include "pfx/aglpfxColorCorrection.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglDynamicTextureCache.h"
#include "utility/aglMultiFilterDrawContext.h"

namespace agl::utl {

ColorCorrectionFilter::~ColorCorrectionFilter() {}

void ColorCorrectionFilter::doInitialize_(sead::Heap* heap) {
    mColorCorrection = new (heap) pfx::ColorCorrection();
    mColorCorrection->initialize(1, heap, false);
    mColorCorrection->mEnable = true;
    addList(mColorCorrection, "color_correction");
}

void ColorCorrectionFilter::doDestroy_() {
    if (mColorCorrection != nullptr) {
        delete mColorCorrection;
        mColorCorrection = nullptr;
    }
}

// NON_MATCHING: register allocation and instruction scheduling only; the same source texture is
// selected, the same output size is clamped and the same dynamic texture, render target, render
// buffer and sampler are set up before the colour correction is drawn, with the same overflow
// checks guarding the map and the draw. The dynamic texture allocator instance is loaded after
// instead of before the current core id.
void ColorCorrectionFilter::doDraw_(agl::DrawContext* draw_context,
                                    MultiFilterDrawContext* context) const {
    if (mColorCorrection == nullptr)
        return;

    agl::TextureData* prev_texture = context->mResultTexture;
    agl::TextureData* src_texture =
        context->mResultTexture != nullptr ? context->mResultTexture : context->mSrcTexture;

    context->mSampler.applyTextureData(*src_texture);

    const s32 width = sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
    const s32 height = sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight());

    {
        const s32 core_id = sead::CoreInfo::getCurrentCoreId();
        if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed())
            mColorCorrection->drawMap(draw_context);
    }

    agl::TextureData* texture = context->mTextureCache.alloc(
        draw_context, "MultiFilterColorCorrection", context->mFormat, width, height, 1, nullptr,
        DynamicTextureCache::AllocateType(), true);
    context->mResultTexture = texture;

    context->mRenderTargetColor.applyTextureData(*texture);

    const sead::Vector2f size(static_cast<f32>(width), static_cast<f32>(height));
    context->mRenderBuffer.setVirtualSize(size);
    context->mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f::zero, size));

    const s32 core_id = sead::CoreInfo::getCurrentCoreId();
    if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed()) {
        context->mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(context->mRenderBuffer);
        viewport.apply(draw_context, context->mRenderBuffer);

        mColorCorrection->draw(draw_context, 0, context->mRenderBuffer, context->mSampler);

        context->mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (prev_texture != nullptr)
        context->mTextureCache.free(prev_texture);

    if (context->mCompSelChanged) {
        context->mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, context->mAlphaCompSel);
        context->mCompSelChanged = false;
    }
}

void ColorCorrectionFilter::doResetParameters_() {
    if (mColorCorrection != nullptr)
        mColorCorrection->resetAll();
}

void ColorCorrectionFilter::doGenMessage_(sead::hostio::Context* context) {
    if (mColorCorrection != nullptr)
        mColorCorrection->genMessageParameters(context);
}

void ColorCorrectionFilter::doListenPropertyEvent_(const sead::hostio::PropertyEvent* event) {
    if (mColorCorrection != nullptr)
        mColorCorrection->listenPropertyEvent(event);
}

}  // namespace agl::utl
