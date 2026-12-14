#pragma once

#include <nn/gfx/detail/gfx_Texture-api.nvn.8.h>
#include <nn/gfx/gfx_Common.h>
#include <nn/gfx/gfx_ResTextureData.h>
#include <basis/seadTypes.h>
#include "KingSystem/Utils/Types.h"

namespace agl::g3d {

/// A runtime texture resource: a ResTextureData and the gfx texture objects it points at.
class ResTextureDataEx {
public:
    ResTextureDataEx();
    virtual ~ResTextureDataEx();

    nn::gfx::ResTextureData mData;                                             // 0x08
    nn::gfx::detail::TextureImpl<nn::gfx::ApiVariationNvn8> mTexture;          // 0xa8
    nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8> mTextureView;  // 0x180
};
KSYS_CHECK_SIZE_NX150(ResTextureDataEx, 0x1c8);

}  // namespace agl::g3d
