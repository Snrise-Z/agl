#include "KingSystem/Graphics/aglSSII.h"

namespace agl::lght {

// NON_MATCHING: identical logic; the address computations for the arguments of the texture
// assignment inside the inlined RenderTargetColor::applyTextureData are scheduled in the opposite
// order, and one address copy is scheduled differently.
void SSII::TexBuf::init(agl::DrawContext*, const agl::TextureData* texture_data, u32 width,
                        u32 height) const {
    mTextureData = texture_data;

    mTextureSampler.applyTextureData(*mTextureData);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 1;
    mTextureSampler.setDirtyFlag(4);

    mRenderTargetColor.applyTextureData(*mTextureData);

    const f32 height_f = static_cast<f32>(height);
    const f32 width_f = static_cast<f32>(width);

    mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width_f, height_f));
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);

    mWidth = width;
    mHeight = height;

    mViewport.setByFrameBuffer(mRenderBuffer);
}

}  // namespace agl::lght
