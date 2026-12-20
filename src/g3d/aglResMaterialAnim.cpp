#include "g3d/aglResMaterialAnim.h"

#include <nn/g3d/g3d_ResMaterialAnimData.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>

namespace agl::g3d {

const char* ResMaterialAnim::GetTextureName(const nn::g3d::ResMaterialAnim* res_material_anim,
                                            s32 index) {
    const auto* anim = reinterpret_cast<const nn::g3d::ResMaterialAnimData*>(res_material_anim);
    return anim->mTextureNameArray[index]->GetData();
}

u16 ResMaterialAnim::GetTextureCount(const nn::g3d::ResMaterialAnim* res_material_anim) {
    const auto* anim = reinterpret_cast<const nn::g3d::ResMaterialAnimData*>(res_material_anim);
    return anim->mTextureCount;
}

void ResMaterialAnim::ForceBindTexture(nn::g3d::ResMaterialAnim* res_material_anim, s32 index,
                                       const nn::gfx::ResTexture* res_texture) {
    auto* anim = reinterpret_cast<nn::g3d::ResMaterialAnimData*>(res_material_anim);

    const void* texture_view = res_texture->ToData().pTextureView.Get();
    const u64 descriptor = res_texture->ToData().userDescriptorSlot.value;

    anim->mTextureViewArray[index] =
        static_cast<const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            texture_view);
    anim->mDescriptorArray[index] = descriptor;
}

void ResMaterialAnim::ReleaseTexture(nn::g3d::ResMaterialAnim* res_material_anim, s32 index) {
    auto* anim = reinterpret_cast<nn::g3d::ResMaterialAnimData*>(res_material_anim);
    anim->mTextureViewArray[index] = nullptr;
    anim->mDescriptorArray[index] = static_cast<u64>(-1);
}

}  // namespace agl::g3d
