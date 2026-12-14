#pragma once

#include <basis/seadTypes.h>

#include <nn/gfx/detail/gfx_Buffer-api.nvn.8.h>
#include <nn/gfx/detail/gfx_Texture-api.nvn.8.h>

namespace nn::g3d {

struct ResMaterialData;

/// Layout of a g3d runtime material object. The NintendoSDK only declares MaterialObj as an opaque
/// type, so the agl g3d helpers reach into the object through this view; the remaining fields are
/// unnamed.
struct MaterialObjData {
    /* 0x00 */ const ResMaterialData* mResMaterial;
    /* 0x08 */ u8 mFlags;
    /* 0x09 */ u8 _09[0x37];
    /// The gfx buffers that hold the material's dynamic data.
    /* 0x40 */ nn::gfx::detail::BufferImpl<nn::gfx::ApiVariationNvn8>* mBufferArray;
    /* 0x48 */ u8 _48[0x8];
    /// The texture views bound to the material.
    /* 0x50 */ const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>**
        mTextureViewArray;
    /// The descriptor slots of the bound textures.
    /* 0x58 */ u64* mDescriptorArray;
    /* 0x60 */ u64 mBufferSize;
    /* 0x68 */ u8 _68[0x10];
    /// Invoked whenever a texture binding changes.
    /* 0x78 */ void (*mTextureViewChangeCallback)(MaterialObjData*, s32);
};

}  // namespace nn::g3d
