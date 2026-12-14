#pragma once

#include <nn/gfx/gfx_ResTextureData.h>
#include <basis/seadTypes.h>
#include "common/aglTextureData.h"
#include "g3d/aglResTextureDataEx.h"

namespace agl::g3d {

class TextureUtilG3D {
public:
    static nn::gfx::ResTextureData* convertToResTexture(ResTextureDataEx* res_texture_data_ex,
                                                        const TextureData& texture_data,
                                                        const char* debug_label);
    static nn::gfx::ResTextureData* convertToResTexture(nn::gfx::ResTextureData* res_texture_data,
                                                        const TextureData& texture_data,
                                                        const char* debug_label);
};

}  // namespace agl::g3d
