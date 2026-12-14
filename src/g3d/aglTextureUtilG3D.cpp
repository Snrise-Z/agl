#include "g3d/aglTextureUtilG3D.h"

namespace agl::g3d {

// NON_MATCHING: the returned address is recomputed instead of being kept in a callee-saved
// register; the stack frame and register usage differ, the logic is identical.
nn::gfx::ResTextureData* TextureUtilG3D::convertToResTexture(ResTextureDataEx* res_texture_data_ex,
                                                             const TextureData& texture_data,
                                                             const char* debug_label) {
    nn::gfx::ResTextureData* data = &res_texture_data_ex->mData;
    texture_data.mTexture.setReference_();
    data->userDescriptorSlot.value = texture_data.mImageByteSize;
    return data;
}

nn::gfx::ResTextureData*
TextureUtilG3D::convertToResTexture(nn::gfx::ResTextureData* res_texture_data,
                                    const TextureData& texture_data, const char* debug_label) {
    texture_data.mTexture.setReference_();
    res_texture_data->userDescriptorSlot.value = texture_data.mImageByteSize;
    return res_texture_data;
}

}  // namespace agl::g3d
