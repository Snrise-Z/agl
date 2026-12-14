#include "g3d/aglTextureDataInitializerG3D.h"

#include <nn/g3d/g3d_ResFile.h>
#include <nn/gfx/detail/gfx_MemoryPool-api.nvn.8.h>
#include <nn/gfx/detail/gfx_Texture-api.nvn.8.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>
#include <nn/util/util_BinaryFormat.h>
#include <nn/util/util_BytePtr.h>

#include "common/aglTextureEnum.h"
#include "detail/aglTextureDataUtil.h"
#include "driver/aglNVNtexture.h"
#include "g3d/aglNW4FToNN.h"

namespace agl::g3d {

void TextureDataInitializerG3D::initialize(TextureData* texture_data, void* data, s32 index) {
    nn::g3d::ResFile* res_file = nn::g3d::ResFile::ResCast(data);
    ResFile::Setup(res_file);
    initialize(texture_data, ResFile::GetTexture(res_file, index));
}

// NON_MATCHING: register allocation differs and the image address offset is computed with 32-bit
// instead of 64-bit arithmetic; the logic is identical.
void TextureDataInitializerG3D::initialize(TextureData* texture_data,
                                           nn::gfx::ResTexture& res_texture) {
    nn::gfx::ResTextureData& data = res_texture.ToData();

    const u32 width = data.textureInfoData.width;
    const u32 height = data.textureInfoData.height;
    const u32 depth = data.textureInfoData.depth;
    const u32 array_length = data.textureInfoData.arrayLength;
    const u16 mip_count = data.textureInfoData.mipCount;
    const TextureFormat format = detail::TextureDataUtil::convFormatNNGfxToAGL(
        static_cast<nn::gfx::ImageFormat>(data.textureInfoData.imageFormat));

    switch (data.imageDimension) {
    case nn::gfx::ImageDimension_1d:
        texture_data->initialize_(TextureType::cTextureType_1D, format, width, 1, 1, mip_count,
                                  TextureAttribute(0), MultiSampleType(0), true);
        break;
    case nn::gfx::ImageDimension_2d:
        texture_data->initialize_(TextureType::cTextureType_2D, format, width, height, 1, mip_count,
                                  TextureAttribute(0), MultiSampleType(0), true);
        break;
    case nn::gfx::ImageDimension_3d:
        texture_data->initialize_(TextureType::cTextureType_3D, format, width, height, depth,
                                  mip_count, TextureAttribute(0), MultiSampleType(0), true);
        break;
    case nn::gfx::ImageDimension_CubeMap:
        texture_data->initialize_(TextureType::cTextureType_CubeMap_Array, format, width, height, 6,
                                  mip_count, TextureAttribute(0), MultiSampleType(0), true);
        break;
    case nn::gfx::ImageDimension_1dArray:
        texture_data->initialize_(TextureType::cTextureType_CubeMap, format, width, array_length, 1,
                                  mip_count, TextureAttribute(0), MultiSampleType(0), true);
        break;
    case nn::gfx::ImageDimension_2dArray:
        texture_data->initialize_(TextureType::cTextureType_1D_Array, format, width, height,
                                  array_length, mip_count, TextureAttribute(0), MultiSampleType(0),
                                  true);
        break;
    case nn::gfx::ImageDimension_CubeMapArray:
        texture_data->initializeCubeMapArray(format, width, height, array_length / 6, mip_count,
                                             TextureAttribute(0));
        break;
    default:
        break;
    }

    nn::gfx::ResTextureContainerData* container = data.pResTextureContainerData.Get();
    auto* memory_pool =
        reinterpret_cast<nn::gfx::detail::MemoryPoolImpl<nn::gfx::ApiVariationNvn8>*>(
            container->pCurrentMemoryPool.Get());
    auto* texture_view =
        reinterpret_cast<nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            data.pTextureView.Get());

    GPUMemVoidAddr image_addr;
    image_addr.mMemoryPool = memory_pool->ToData()->pNvnMemoryPool;
    nn::util::BytePtr image_data(container->pTextureData.Get(),
                                 sizeof(nn::util::BinaryBlockHeader));
    image_addr.mAlignmentAddr =
        static_cast<u32>(image_data.Distance(data.pMipPtrArray.Get()->Get()));
    image_addr.mAddress = 0;
    texture_data->setImagePtr(image_addr, 1);

    texture_data->mTexture.setDirect(*static_cast<NVNtexture*>(texture_view->ToData()->pNvnTexture),
                                     static_cast<int>(data.userDescriptorSlot.value));
}

}  // namespace agl::g3d
