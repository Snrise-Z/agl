#include "g3d/aglNW4FToNN.h"

#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>

namespace agl::g3d {

s32 ResFile::GetTextureCount(const nn::g3d::ResFile* res_file) {
    nn::gfx::ResTextureFile* texture_file = getResTextureFile(res_file);
    if (texture_file == nullptr)
        return 0;

    // GetTextureDic() is inlined in the original, but only declared in the SDK headers.
    return texture_file->ToData().textureContainerData.pTextureDic.Get()->GetCount();
}

nn::gfx::ResTexture& ResFile::GetTexture(nn::g3d::ResFile* res_file, s32 index) {
    nn::gfx::ResTexture* res_texture = nullptr;

    nn::gfx::ResTextureFile* texture_file = getResTextureFile(res_file);
    if (texture_file != nullptr) {
        // GetResTexture() is inlined in the original, but only declared in the SDK headers.
        res_texture =
            texture_file->ToData().textureContainerData.pTexturePtrArray.Get()[index].Get();
    }

    return *res_texture;
}

const char* ResFile::GetTextureName(const nn::g3d::ResFile* res_file, s32 index) {
    nn::gfx::ResTextureFile* texture_file = getResTextureFile(res_file);
    if (texture_file == nullptr)
        return nullptr;

    nn::gfx::ResTexture* res_texture =
        texture_file->ToData().textureContainerData.pTexturePtrArray.Get()[index].Get();

    // GetName() is inlined in the original, but only declared in the SDK headers.
    return res_texture->ToData().pName.Get()->GetData();
}

}  // namespace agl::g3d
