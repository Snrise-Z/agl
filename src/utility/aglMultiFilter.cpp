#include "utility/aglMultiFilter.h"

#include <gfx/seadFrameBuffer.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglDrawContext.h"
#include "common/aglTextureData.h"
#include "utility/aglImageFilter2D.h"

namespace agl::utl {

void MultiFilter::setUseTextureAlpha(bool use_texture_alpha) {
    mAlphaCompSel =
        use_texture_alpha ? TextureCompSel::cTextureCompSel_A : TextureCompSel::cTextureCompSel_One;
}

void MultiFilter::freeResultTexture() const {
    if (mResultTexture != nullptr) {
        mTextureCache.free(mResultTexture);
        mResultTexture = nullptr;
    }
    mTextureCache.end();
}

// NON_MATCHING: instruction scheduling and register allocation only; the same result info is
// filled, the same result sampler and active filter units are updated and the same object is
// returned.
const MultiFilterResultInfo& MultiFilter::calcResultInfo(s32 width, s32 height) const {
    if (!mIsEnabled)
        return mResultInfo;

    if ((mActiveFilterList.size() < 1 || mActiveFilterList.front() == nullptr) &&
        !mResultSampler.mEnable.ref())
        return mResultInfo;

    mResultInfo.mFormat = agl::TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
    mResultInfo.mWidth = width;
    mResultInfo.mHeight = height;
    mResultInfo.mMaxWidth = width;
    mResultInfo.mMaxHeight = height;

    if (mResultSampler.mEnable.ref()) {
        const MultiFilterUnit* result_sampler = &mResultSampler;
        result_sampler->doCalcResultInfo_(&mResultInfo);
    }

    for (auto it = mActiveFilterList.begin(); it != mActiveFilterList.end(); ++it) {
        MultiFilterUnit* unit = *it;
        if (unit->mEnable.ref())
            unit->doCalcResultInfo_(&mResultInfo);
    }

    return mResultInfo;
}

void MultiFilter::drawDebug(agl::DrawContext* draw_context,
                            const sead::LogicalFrameBuffer& frame_buffer,
                            const sead::Viewport& viewport) const {
    if (!mIsEnabled)
        return;

    if ((mActiveFilterList.size() < 1 || mActiveFilterList.front() == nullptr) &&
        !mResultSampler.mEnable.ref())
        return;

    if (!mIsDebugDraw)
        return;

    if (mResultTexture == nullptr)
        return;

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    viewport.apply(draw_context, frame_buffer);

    agl::TextureSampler sampler(*mResultTexture);

    const sead::Vector2f& virtual_size = frame_buffer.getVirtualSize();
    const sead::BoundBox2f& physical_area = frame_buffer.getPhysicalArea();
    sead::Vector2f scale(virtual_size.x / (physical_area.getMax().x - physical_area.getMin().x),
                         virtual_size.y / (physical_area.getMax().y - physical_area.getMin().y));

    ImageFilter2D::drawTexture(draw_context, sampler, viewport, scale, sead::Vector2f::zero);
}

}  // namespace agl::utl
