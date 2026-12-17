#pragma once

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"

/// The GPU objects a single BC compression pass of agl::TextureData draws with. Defined with its
/// qualified name because it holds a TextureData by value, which needs the class to be complete.
class agl::TextureData::CompressToWork {
public:
    explicit CompressToWork(const TextureData& texture_data);

    // The texture the pass compresses into and the array slice and mip level it goes to, followed
    // by the array slice and mip level the source texture is read from.
    const TextureData* mDstTexture;        // 0x00
    s32 mDstArraySlice;                    // 0x08
    s32 mDstMipLevel;                      // 0x0c
    s32 mSrcArraySlice;                    // 0x10
    s32 mSrcMipLevel;                      // 0x14
    TextureData mTextureData;              // 0x18, the source texture the sampler reads
    RenderBuffer* mpRenderBuffer;          // 0x140, the frame buffer the pass renders into
    RenderTargetColor mRenderTargetColor;  // 0x148
    TextureSampler mTextureSampler;        // 0x2c0
    RenderBuffer mRenderBuffer;            // 0x430
};

static_assert(sizeof(agl::TextureData::CompressToWork) == 0x498,
              "agl::TextureData::CompressToWork size");
