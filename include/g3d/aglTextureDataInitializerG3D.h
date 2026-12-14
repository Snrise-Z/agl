#pragma once

#include "common/aglTextureData.h"

namespace nn::gfx {
class ResTexture;
}

namespace agl::g3d {

class TextureDataInitializerG3D {
public:
    static void initialize(TextureData* texture_data, void* data, s32 index);
    static void initialize(TextureData* texture_data, nn::gfx::ResTexture& res_texture);
};

}  // namespace agl::g3d
