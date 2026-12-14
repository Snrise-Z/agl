#include "g3d/aglResTexture.h"

#include <nn/gfx/detail/gfx_MemoryPool-api.nvn.8.h>
#include <nn/gfx/detail/gfx_Texture-api.nvn.8.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>
#include <nn/gfx/gfx_TextureInfo.h>
#include <nn/util/util_BinaryFormat.h>
#include <nn/util/util_BytePtr.h>

#include "driver/aglNVNMgr.h"

namespace agl::g3d {

// NON_MATCHING: the container fields and the device are loaded in a different
// order and kept in different registers; the same texture and texture view are
// initialized.
void ResTexture::Initialize(nn::gfx::ResTexture* res_texture) {
    nn::gfx::ResTextureData& data = res_texture->ToData();

    nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* texture_view =
        static_cast<nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            data.pTextureView.Get());
    texture_view->ToData()->userPtr = res_texture;

    nn::gfx::detail::TextureImpl<nn::gfx::ApiVariationNvn8>* texture =
        static_cast<nn::gfx::detail::TextureImpl<nn::gfx::ApiVariationNvn8>*>(data.pTexture.Get());

    nn::gfx::ResTextureContainerData* container = data.pResTextureContainerData.Get();
    nn::gfx::detail::MemoryPoolImpl<nn::gfx::ApiVariationNvn8>* memory_pool =
        static_cast<nn::gfx::detail::MemoryPoolImpl<nn::gfx::ApiVariationNvn8>*>(
            container->pCurrentMemoryPool.Get());

    nn::util::BytePtr texture_data(container->pTextureData.Get(),
                                   sizeof(nn::util::BinaryBlockHeader));
    const ptrdiff_t offset =
        container->memoryPoolOffsetBase + texture_data.Distance(data.pMipPtrArray.Get()->Get());

    nn::gfx::Device* device = driver::NVNMgr::instance()->getDevice();
    texture->Initialize(device, reinterpret_cast<const nn::gfx::TextureInfo&>(data.textureInfoData),
                        memory_pool, offset, data.textureDataSize);

    nn::gfx::TextureViewInfo view_info;
    view_info.SetDefault();
    view_info.SetImageDimension(static_cast<nn::gfx::ImageDimension>(data.imageDimension));
    view_info.SetChannelMapping(static_cast<nn::gfx::ChannelMapping>(data.channelMapping[0]),
                                static_cast<nn::gfx::ChannelMapping>(data.channelMapping[1]),
                                static_cast<nn::gfx::ChannelMapping>(data.channelMapping[2]),
                                static_cast<nn::gfx::ChannelMapping>(data.channelMapping[3]));
    view_info.SetImageFormat(static_cast<nn::gfx::ImageFormat>(data.textureInfoData.imageFormat));
    view_info.SetTexturePtr(data.pTexture.Get());
    view_info.EditSubresourceRange().EditArrayRange().SetArrayLength(
        data.textureInfoData.arrayLength);
    view_info.EditSubresourceRange().EditMipRange().SetMipCount(data.textureInfoData.mipCount);

    static_cast<nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
        data.pTextureView.Get())
        ->Initialize(device, view_info);

    data.userDescriptorSlot.value = driver::NVNMgr::instance()->registerTexture(
        static_cast<const NVNtexture*>(texture_view->ToData()->pNvnTexture),
        static_cast<const NVNtextureView*>(texture_view->ToData()->pNvnTextureView),
        data.pName.Get()->GetData());
}

void ResTexture::Finalize(nn::gfx::ResTexture* res_texture) {
    nn::gfx::ResTextureData& data = res_texture->ToData();

    static_cast<nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
        data.pTextureView.Get())
        ->ToData()
        ->userPtr = nullptr;

    if (static_cast<s32>(data.userDescriptorSlot.value) != -1) {
        driver::NVNMgr::instance()->releaseTexture(data.userDescriptorSlot.value);

        nn::gfx::Device* device = driver::NVNMgr::instance()->getDevice();
        static_cast<nn::gfx::detail::TextureImpl<nn::gfx::ApiVariationNvn8>*>(data.pTexture.Get())
            ->Finalize(device);
        static_cast<nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            data.pTextureView.Get())
            ->Finalize(device);
    }
    data.userDescriptorSlot.value = 0;
}

}  // namespace agl::g3d
