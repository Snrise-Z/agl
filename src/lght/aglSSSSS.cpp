#include "KingSystem/Graphics/aglSSSSS.h"

namespace agl::lght {

// NON_MATCHING: identical logic; the texture assignment inside the inlined applyTextureData has
// the addresses of its arguments computed in the opposite order for both render targets, and the
// texture argument of the sampler update is set up earlier.
void SSSSS::TexBuf::init(agl::DrawContext*, const agl::TextureData* texture_data) const {
    u32 width = texture_data->getWidth();
    const s32 min_height = texture_data->getMinHeight_();
    const TextureFormat format = texture_data->getTextureFormat();
    u32 height = texture_data->getHeight();

    mTextureData = texture_data;
    // The depth formats follow the color formats, so the depth ones form the last four entries.
    mIsDepth = format >= TextureFormat::cTextureFormat_Depth_16 &&
               format <= TextureFormat::cTextureFormat_Depth_32_float_Stencil_8;

    mTextureSampler.applyTextureData(*mTextureData);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 1;
    mTextureSampler.setDirtyFlag(4);

    if (width <= 1)
        width = 1;
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    if (mIsDepth) {
        mRenderTargetDepth.applyTextureData(*mTextureData);
    } else {
        mRenderTargetColor.applyTextureData(*mTextureData);

        const f32 width_f = static_cast<f32>(width);
        const f32 height_f = static_cast<f32>(height);

        mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
        mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width_f, height_f));
        mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    }

    mWidth = width;
    mHeight = height;

    mViewport.setByFrameBuffer(mRenderBuffer);
}

SSSSS::Context::Context() : mFlags(0) {}

}  // namespace agl::lght
