#include "g3d/aglResMaterial.h"

#include <nn/g3d/g3d_ResMaterialData.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>

namespace agl::g3d {

nn::gfx::ResTexture* ResMaterial::GetTexture(const nn::g3d::ResMaterial* res_material, s32 index) {
    const auto* material = reinterpret_cast<const nn::g3d::ResMaterialData*>(res_material);

    const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* texture_view =
        material->mTextureViewArray[index];
    if (texture_view == nullptr)
        return nullptr;

    return static_cast<nn::gfx::ResTexture*>(texture_view->ToData()->userPtr);
}

void ResMaterial::ForceBindTexture(nn::g3d::ResMaterial* res_material, s32 index,
                                   const nn::gfx::ResTexture* res_texture) {
    auto* material = reinterpret_cast<nn::g3d::ResMaterialData*>(res_material);

    const void* texture_view = res_texture->ToData().pTextureView.Get();
    const u64 descriptor = res_texture->ToData().userDescriptorSlot.value;

    material->mTextureViewArray[index] =
        static_cast<const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            texture_view);
    material->mDescriptorArray[index] = descriptor;
}

const char* ResMaterial::GetTextureName(const nn::g3d::ResMaterial* res_material, s32 index) {
    const auto* material = reinterpret_cast<const nn::g3d::ResMaterialData*>(res_material);
    return material->mTextureNameArray[index]->GetData();
}

void ResMaterial::ReleaseTexture(nn::g3d::ResMaterial* res_material, s32 index) {
    auto* material = reinterpret_cast<nn::g3d::ResMaterialData*>(res_material);
    material->mTextureViewArray[index] = nullptr;
    material->mDescriptorArray[index] = static_cast<u64>(-1);
}

}  // namespace agl::g3d
