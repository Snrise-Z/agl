#pragma once

#include <basis/seadTypes.h>

namespace nn::gfx {
class ResTexture;
}

namespace nn::g3d {
class ResMaterial;
}

namespace agl::g3d {

/// Provides access to the texture slots of a g3d material resource.
class ResMaterial {
public:
    static nn::gfx::ResTexture* GetTexture(const nn::g3d::ResMaterial*, s32 index);
    static void ForceBindTexture(nn::g3d::ResMaterial*, s32 index,
                                 const nn::gfx::ResTexture* res_texture);
    static const char* GetTextureName(const nn::g3d::ResMaterial*, s32 index);
    static void ReleaseTexture(nn::g3d::ResMaterial*, s32 index);
};

}  // namespace agl::g3d
