#pragma once

#include <basis/seadTypes.h>

namespace nn::gfx {
class ResTexture;
}

namespace nn::g3d {
class ResMaterialAnim;
}

namespace agl::g3d {

/// Provides access to the texture slots of a g3d material animation resource.
class ResMaterialAnim {
public:
    static const char* GetTextureName(const nn::g3d::ResMaterialAnim*, s32 index);
    static u16 GetTextureCount(const nn::g3d::ResMaterialAnim*);
    static void ForceBindTexture(nn::g3d::ResMaterialAnim*, s32 index,
                                 const nn::gfx::ResTexture* res_texture);
    static void ReleaseTexture(nn::g3d::ResMaterialAnim*, s32 index);
};

}  // namespace agl::g3d
