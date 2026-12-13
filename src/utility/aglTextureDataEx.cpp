#include "utility/aglTextureDataEx.h"
#include "common/aglTextureFormatInfo.h"

namespace agl::utl {

// NON_MATCHING: only instruction scheduling and register allocation differ; the logic is the
// same.
void TextureDataEx::initialize(TextureFormat format, TextureType type, u32 width, u32 height,
                               u32 mip_level_num, MultiSampleType multi_sample_type, u32 depth,
                               GPUMemVoidAddr* image_addr, u32 flags) {
    u32 compress = flags & 1;

    mLastUsedTime = 0;
    mMemoryBlock = nullptr;
    mAllocatorIndex = 0;
    mIndex = 0;
    mAllocatedSize = 0;
    mContext = nullptr;
    mStateFlags = (mStateFlags & ~u32(3)) | 1;
    mMipLevelNum = mip_level_num;
    mFlags = flags;

    if ((flags & 4) != 0 && TextureFormatInfo::isRenderTargetCompressAvailable(format))
        compress = ((((mFormatFlags >> 4) & 2) | compress) ^ 2);

    const TextureAttribute attr = static_cast<TextureAttribute>(((mFlags >> 1) & 4) | compress);

    switch (type) {
    case TextureType::cTextureType_1D:
        TextureData::initialize_(type, format, width, 1, 1, mip_level_num, attr, MultiSampleType(0),
                                 true);
        break;
    case TextureType::cTextureType_2D:
        TextureData::initialize_(type, format, width, height, 1, mip_level_num, attr,
                                 MultiSampleType(0), true);
        break;
    case TextureType::cTextureType_3D:
        TextureData::initialize_(type, format, width, height, depth, mip_level_num, attr,
                                 MultiSampleType(0), true);
        break;
    case TextureType::cTextureType_CubeMap:
        TextureData::initialize_(type, format, width, depth, 1, mip_level_num, attr,
                                 MultiSampleType(0), true);
        break;
    case TextureType::cTextureType_1D_Array:
        TextureData::initialize_(type, format, width, height, depth, mip_level_num, attr,
                                 MultiSampleType(0), true);
        break;
    case TextureType::cTextureType_2D_Array:
        if (MultiSampleType(1) <= multi_sample_type)
            TextureData::initialize_(type, format, width, height, 1, 1, attr, multi_sample_type,
                                     true);
        else
            TextureData::initialize_(TextureType::cTextureType_2D, format, width, height, 1, 1,
                                     attr, MultiSampleType(0), true);
        break;
    case TextureType::cTextureType_2D_MSAA:
    case TextureType::cTextureType_2D_MSAA_Array:
        break;
    case TextureType::cTextureType_CubeMap_Array:
        if (depth != 1)
            TextureData::initializeCubeMapArray(format, width, height, depth, mip_level_num, attr);
        else
            TextureData::initialize_(type, format, width, height, 6, mip_level_num, attr,
                                     MultiSampleType(0), true);
        break;
    }

    const u32 alignment = mSurface.mAlignment;
    const u32 storage_size = mSurface.mStorageSize;
    mAllocateArg.mAlignment = alignment;
    mAllocateArg.mStorageSize = storage_size;

    const u32 mip_size = mSurface.mMipLevelNum < 2 ? 0 : mSurface.mMipSize;
    mAllocateArg.mSecondaryAlignment = 4;
    mAllocateArg.mMipSize = mip_size;
    mAllocateArg.mSecondarySize = 0;
    mAllocateArg.mStorageClass = mSurface.mStorageClass;

    u32 total_size = storage_size;
    if (mip_size != 0)
        total_size = ((storage_size + alignment - 1) & -alignment) + mip_size;
    mAllocateArg.mTotalSize = total_size + alignment;
}

// NON_MATCHING: only instruction scheduling and register allocation differ; the logic is the
// same.
void TextureDataEx::reset(DrawContext* draw_context, const sead::SafeString& name,
                          bool update_image, u32 last_used_time) {
    if (update_image) {
        const u32 old_image_byte_size = mImageByteSize;

        GPUMemVoidAddr image_addr;
        image_addr.mMemoryPool = mMemoryBlock->mImageAddr.mMemoryPool;
        image_addr.mAlignmentAddr = mMemoryBlock->mImageAddr.mAlignmentAddr;
        image_addr.mAddress = mMemoryBlock->mImageAddr.mAddress;
        TextureData::setImagePtr(image_addr, 0);

        if (mMemoryBlock->mMipAddr.isValid())
            TextureData::setMipPtr(mMemoryBlock->mMipAddr);

        mStateFlags = old_image_byte_size != mImageByteSize ? static_cast<u8>(mStateFlags | 2) :
                                                              static_cast<u8>(mStateFlags & ~2);
    }

    mAllocatedSize = mContext->mAllocators[mAllocatorIndex].mAllocatedSize;
    mName = name;
    TextureData::setCompSelDefault();
    mLastUsedTime = last_used_time;
}

}  // namespace agl::utl
