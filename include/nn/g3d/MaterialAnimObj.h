#pragma once

#include <basis/seadTypes.h>

#include <nn/gfx/detail/gfx_Texture-api.nvn.8.h>

namespace nn::g3d {

/// Partial model of a g3d runtime material animation object. Only the texture slot tables used by
/// the agl g3d helpers are declared.
class MaterialAnimObj {
public:
    /* 0x00 */ u8 _00[0x90];
    /// The texture views bound to the animation.
    /* 0x90 */ const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>**
        mTextureViewArray;
    /// The descriptor slots of the bound textures.
    /* 0x98 */ u64* mDescriptorArray;
};

}  // namespace nn::g3d
