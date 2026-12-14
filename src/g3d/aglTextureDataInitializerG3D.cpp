#include "g3d/aglTextureDataInitializerG3D.h"

#include <nn/g3d/g3d_ResFile.h>
#include <nn/gfx/gfx_ResTexture.h>

#include "g3d/aglNW4FToNN.h"

namespace agl::g3d {

void TextureDataInitializerG3D::initialize(TextureData* texture_data, void* data, s32 index) {
    nn::g3d::ResFile* res_file = nn::g3d::ResFile::ResCast(data);
    ResFile::Setup(res_file);
    initialize(texture_data, ResFile::GetTexture(res_file, index));
}

}  // namespace agl::g3d
