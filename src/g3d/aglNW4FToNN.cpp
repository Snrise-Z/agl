#include "g3d/aglNW4FToNN.h"

#include <nn/g3d/g3d_ResFile.h>
#include <nn/g3d/g3d_ResMaterialData.h>
#include <nn/g3d/g3d_ResModelData.h>
#include <nn/gfx/detail/gfx_MemoryPool-api.nvn.8.h>
#include <nn/gfx/detail/gfx_Sampler-api.nvn.8.h>
#include <nn/gfx/detail/gfx_Texture-api.nvn.8.h>
#include <nn/gfx/gfx_Enum.h>
#include <nn/gfx/gfx_MemoryPoolInfo.h>
#include <nn/gfx/gfx_ResShader.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>
#include <nn/gfx/gfx_TextureInfo.h>
#include <nn/util/util_BinaryFormat.h>
#include <nn/util/util_BytePtr.h>
#include <nn/util/util_ResDic.h>
#include <nn/util/util_StringView.h>

#include "driver/aglNVNMgr.h"
#include "g3d/aglResTexture.h"

namespace agl::g3d {

namespace {

/// The name the texture file of a resource has in its embedded file dictionary.
constexpr const char* sTextureFileName = "textures.bntx";

/// The embedded file table entries are 16-byte records whose first word points to the file data;
/// the record type itself is not declared in the SDK headers.
constexpr s64 cEmbeddedFileSize = 0x10;

/// Interprets the memory pool pointer stored in a texture container.
nn::gfx::detail::MemoryPoolImpl<nn::gfx::ApiVariationNvn8>*
getMemoryPoolImpl(nn::util::BinTPtr<void>& memory_pool) {
    return static_cast<nn::gfx::detail::MemoryPoolImpl<nn::gfx::ApiVariationNvn8>*>(
        memory_pool.Get());
}

}  // namespace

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
        getMemoryPoolImpl(container->pCurrentMemoryPool);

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

// NON_MATCHING: inside the inlined texture initialization the texture container fields and the
// device are loaded in a different order, the address of the texture info and the memory pool
// offset are formed in the opposite order, and the arguments of the NVN sampler registration are
// loaded in a different order. Every call, condition and store is identical.
void ResFile::Setup(nn::g3d::ResFile* res_file) {
    res_file->Setup(driver::NVNMgr::instance()->getDevice());

    nn::gfx::ResTextureFile* texture_file = getResTextureFile(res_file);
    if (texture_file != nullptr) {
        nn::gfx::ResTextureContainerData& container = texture_file->ToData().textureContainerData;
        if (getMemoryPoolImpl(container.pTextureMemoryPool)->ToData()->state ==
            nn::gfx::MemoryPoolImplData<nn::gfx::ApiVariationNvn8>::State_Initialized)
            return;

        nn::gfx::Device* device = driver::NVNMgr::instance()->getDevice();
        {
            // The memory pool covers the texture data block the textures are stored in.
            nn::gfx::MemoryPoolInfo info;
            info.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuInvisible |
                                       nn::gfx::MemoryPoolProperty_GpuCached);
            nn::util::BinaryBlockHeader* texture_data =
                static_cast<nn::util::BinaryBlockHeader*>(container.pTextureData.Get());
            info.SetPoolMemory(texture_data + 1,
                               texture_data->GetBlockSize() - sizeof(nn::util::BinaryBlockHeader));

            getMemoryPoolImpl(container.pTextureMemoryPool)->Initialize(device, info);
        }
        container.pCurrentMemoryPool = container.pTextureMemoryPool;
        container.memoryPoolOffsetBase = 0;

        const s32 texture_count = container.pTextureDic.Get()->GetCount();
        for (s32 i = 0; i < texture_count; ++i)
            ResTexture::Initialize(container.pTexturePtrArray.Get()[i].Get());
    }

    // Register the samplers of the resource's materials.
    for (s32 i = 0; i < res_file->mModelCount; ++i) {
        nn::g3d::ResModelData& model =
            reinterpret_cast<nn::g3d::ResModelData*>(res_file->mModels)[i];
        for (s32 j = 0; j < model.mMaterialCount; ++j) {
            nn::g3d::ResMaterialData& material = model.mMaterials[j];
            for (s32 k = 0; k < material.mSamplerCount; ++k) {
                material.mSamplerIdArray[k] = driver::NVNMgr::instance()->registerSampler(
                    static_cast<const NVNsampler*>(material.mSamplerArray[k].ToData()->pNvnSampler),
                    nullptr);
            }
        }
    }
}

// NON_MATCHING: the call that casts the embedded file is not turned into a tail branch because the
// pointer it returns is cast to the texture file type first; the same file is cast and returned.
nn::gfx::ResTextureFile* ResFile::getResTextureFile(nn::g3d::ResFile* res_file) {
    const nn::util::ResDic* dic =
        reinterpret_cast<const nn::util::ResDic*>(res_file->mEmbeddedFilesDictOffset);
    if (dic == nullptr)
        return nullptr;

    // The texture file is stored as an embedded file of the resource.
    const s32 index = dic->FindIndex(nn::util::string_view(sTextureFileName));
    if (index == nn::util::ResDic::Npos)
        return nullptr;

    const void* const* texture_file = reinterpret_cast<const void* const*>(
        res_file->mEmbeddedFilesOffset + static_cast<s64>(index) * cEmbeddedFileSize);
    if (texture_file == nullptr)
        return nullptr;

    // The original casts the embedded file with the shader-file variant of ResCast, which is
    // identical to the texture-file variant.
    return reinterpret_cast<nn::gfx::ResTextureFile*>(
        nn::gfx::ResShaderFile::ResCast(const_cast<void*>(*texture_file)));
}

void ResFile::Cleanup(nn::g3d::ResFile* res_file) {
    res_file->Cleanup(driver::NVNMgr::instance()->getDevice());

    nn::gfx::ResTextureFile* texture_file = getResTextureFile(res_file);
    if (texture_file != nullptr) {
        nn::gfx::ResTextureContainerData& container = texture_file->ToData().textureContainerData;
        if (getMemoryPoolImpl(container.pTextureMemoryPool)->ToData()->state ==
            nn::gfx::MemoryPoolImplData<nn::gfx::ApiVariationNvn8>::State_NotInitialized)
            return;

        const s32 texture_count = container.pTextureDic.Get()->GetCount();
        for (s32 i = 0; i < texture_count; ++i)
            ResTexture::Finalize(container.pTexturePtrArray.Get()[i].Get());

        if (container.pCurrentMemoryPool.Get() == container.pTextureMemoryPool.Get())
            getMemoryPoolImpl(container.pTextureMemoryPool)
                ->Finalize(driver::NVNMgr::instance()->getDevice());
        container.pCurrentMemoryPool.Clear();
    }

    // Release the NVN samplers of the resource's materials.
    for (s32 i = 0; i < res_file->mModelCount; ++i) {
        nn::g3d::ResModelData& model =
            reinterpret_cast<nn::g3d::ResModelData*>(res_file->mModels)[i];
        for (s32 j = 0; j < model.mMaterialCount; ++j) {
            nn::g3d::ResMaterialData& material = model.mMaterials[j];
            for (s32 k = 0; k < material.mSamplerCount; ++k) {
                const u64 sampler_id = material.mSamplerIdArray[k];
                if (sampler_id != static_cast<u64>(-1))
                    driver::NVNMgr::instance()->releaseSampler(static_cast<u32>(sampler_id));
            }
        }
    }
}

// NON_MATCHING: the call that casts the embedded file is not turned into a tail branch because the
// pointer it returns is cast to the texture file type first; the same file is cast and returned.
nn::gfx::ResTextureFile* ResFile::getResTextureFile(const nn::g3d::ResFile* res_file) {
    const nn::util::ResDic* dic =
        reinterpret_cast<const nn::util::ResDic*>(res_file->mEmbeddedFilesDictOffset);
    if (dic == nullptr)
        return nullptr;

    const s32 index = dic->FindIndex(nn::util::string_view(sTextureFileName));
    if (index == nn::util::ResDic::Npos)
        return nullptr;

    const void* const* texture_file = reinterpret_cast<const void* const*>(
        res_file->mEmbeddedFilesOffset + static_cast<s64>(index) * cEmbeddedFileSize);
    if (texture_file == nullptr)
        return nullptr;

    return reinterpret_cast<nn::gfx::ResTextureFile*>(
        nn::gfx::ResShaderFile::ResCast(const_cast<void*>(*texture_file)));
}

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

nn::gfx::ResTexture& ResFile::GetTexture(nn::g3d::ResFile* res_file, const char* name) {
    nn::gfx::ResTexture* res_texture = nullptr;

    nn::gfx::ResTextureFile* texture_file = getResTextureFile(res_file);
    if (texture_file != nullptr) {
        const nn::util::ResDic* dic = texture_file->ToData().textureContainerData.pTextureDic.Get();
        const s32 index = dic->FindIndex(nn::util::string_view(name));
        if (index != nn::util::ResDic::Npos)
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
