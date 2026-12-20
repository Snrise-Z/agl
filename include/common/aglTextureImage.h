#pragma once

#include <nvn/nvn.h>
#include <thread/seadAtomic.h>
#include "common/aglTextureData.h"
#include "driver/aglNVNimage.h"

namespace agl {

class DrawContext;
class ShaderLocation;

/// A texture that can be bound to a compute image at a chosen array slice and mip level.
class TextureImage : public TextureData {
public:
    TextureImage(u32 mip_level, u32 array_slice);
    void applyTextureData(const TextureData& texture, u32 mip_level, u32 array_slice);
    /// Applies the texture data while keeping the image's current array slice and mip level.
    void applyTextureData(const TextureData& texture) {
        applyTextureData(texture, mMipLevel, mArraySlice);
    }
    bool activate(DrawContext* draw_context, const ShaderLocation& location) const;

private:
    mutable sead::Atomic<u32> mFlags;     // 0x128
    u16 mArraySlice;                      // 0x12c
    u8 mMipLevel;                         // 0x12e
    mutable driver::NVNimage_ mImage;     // 0x130
    mutable NVNtextureView mTextureView;  // 0x138
};

static_assert(sizeof(TextureImage) == 0x160, "TextureImage size mismatch");

}  // namespace agl
