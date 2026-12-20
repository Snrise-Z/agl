#include "g3d/aglMaterialAnimObj.h"

#include <nn/g3d/g3d_MaterialAnimObj.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>

namespace agl::g3d {

void MaterialAnimObj::SetResTexture(nn::g3d::MaterialAnimObj* material_anim_obj, s32 index,
                                    nn::gfx::ResTexture* res_texture) {
    const void* texture_view = res_texture->ToData().pTextureView.Get();
    const u64 descriptor = res_texture->ToData().userDescriptorSlot.value;

    material_anim_obj->mTextureViewArray[index] =
        static_cast<const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            texture_view);
    material_anim_obj->mDescriptorArray[index] = descriptor;
}

}  // namespace agl::g3d
