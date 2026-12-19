#include "KingSystem/Graphics/aglSSII.h"

namespace agl::lght {

// TexBuf::init lives in its own translation unit: were it defined next to its callers, the compiler
// would drop its unused DrawContext argument at the call sites and the callers would no longer
// match the original.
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
