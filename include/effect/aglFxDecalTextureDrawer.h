#pragma once

#include <basis/seadTypes.h>

namespace agl {

class DrawContext;
class TextureData;
class UniformBlock;

namespace fx {

/// Draws the texture array the decal ambient occlusion is rendered into: the source texture is
/// copied into a temporary texture, blurred and then written into one slice of the destination.
class DecalTextureDrawer {
public:
    /// `mip_level` is part of the signature, but the original never reads it: the temporary
    /// textures and the destination are always drawn at mip level 0.
    static void drawTextureAry(DrawContext* draw_context, const UniformBlock& uniform_block,
                               TextureData* dst, s32 dst_array_slice, TextureData* src,
                               s32 mip_level, s32 blur_level, bool is_r8_format);
};

}  // namespace fx
}  // namespace agl
