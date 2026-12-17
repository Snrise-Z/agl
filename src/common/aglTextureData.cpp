#include "common/aglTextureData.h"

#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>

#include "common/aglDrawContext.h"
#include "common/aglTextureDataCompressToWork.h"
#include "common/aglTextureFormatInfo.h"
#include "detail/aglTextureDataUtil.h"
#include "driver/aglNVNMgr.h"
#include "utility/aglImageFilter2D.h"

namespace agl {

s32 TextureData::getMinHeight_() const {
    if (mSurface.mTextureType != u16(TextureType::cTextureType_CubeMap))
        return 1;

    return mSurface.mHeight;
}

TextureData::TextureData()
    : mImageAddr{nullptr, 0, 0}, mMipAddr{nullptr, 0, 0}, mSurface(), mTextureFormat(0),
      mMipLevelNumMax(1), mTexture(), mDebugLabel("agl::TextureData") {}

void TextureData::initialize_(TextureType texture_type, TextureFormat format, u32 width, u32 height,
                              u32 depth, u32 mip_level_num, TextureAttribute attribute,
                              MultiSampleType multi_sample_type, bool calc_size) {
    mTextureFormat = static_cast<u16>(format);
    mSurface.initialize(texture_type, format, mip_level_num, attribute, multi_sample_type);
    // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
    reinterpret_cast<GPUMemAddrBase*>(&mImageAddr)->invalidate();
    reinterpret_cast<GPUMemAddrBase*>(&mMipAddr)->invalidate();
    initializeSize_(width, height, depth);
    setMipLevelNum_(mip_level_num, calc_size);
}

// NON_MATCHING: the compiler splits the loop into one copy per texture type it can resolve the
// slice minimum for and recomputes the minimum height inside those copies instead of once before
// them; the loop condition and the resulting mip level count are the same.
void TextureData::initializeSize_(u32 width, u32 height, u32 depth) {
    mSurface.initializeSize(width, height, depth);

    // Array and MSAA textures of these kinds hold a single mip level.
    if (mSurface.mTextureType == u16(TextureType::cTextureType_2D_Array) ||
        mSurface.mTextureType == u16(TextureType::cTextureType_2D_MSAA)) {
        mMipLevelNumMax = 1;
        return;
    }

    // A dimension stops changing once halving it no longer changes its size, which happens when it
    // has reached its minimum size for the texture type. The image has as many mip levels as it
    // takes for all three dimensions to get there.
    u32 mip_level_num = 1;
    for (;;) {
        const s32 min_height = getMinHeight_();
        if (sead::Mathi::max(s32(mSurface.mWidth >> mip_level_num), 1) !=
                sead::Mathi::max(s32(mSurface.mWidth >> (mip_level_num - 1)), 1) ||
            sead::Mathi::max(min_height, s32(mSurface.mHeight >> mip_level_num)) !=
                sead::Mathi::max(min_height, s32(mSurface.mHeight >> (mip_level_num - 1))) ||
            sead::Mathi::max(getMinSlice_(), s32(mSurface.mDepth >> mip_level_num)) !=
                sead::Mathi::max(getMinSlice_(), s32(mSurface.mDepth >> (mip_level_num - 1)))) {
            mip_level_num++;
            continue;
        }
        break;
    }
    mMipLevelNumMax = static_cast<u8>(mip_level_num);
}

void TextureData::initializeCubeMapArray(TextureFormat format, u32 width, u32 height,
                                         u32 cube_map_num, u32 mip_level_num,
                                         TextureAttribute attribute) {
    // A cube map array slice is one cube map face, so the image has six slices per cube map.
    const u32 depth = cube_map_num * 6;
    mTextureFormat = static_cast<u16>(format);
    mSurface.initialize(TextureType::cTextureType_CubeMap_Array, format, mip_level_num, attribute,
                        MultiSampleType(0));
    // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
    reinterpret_cast<GPUMemAddrBase*>(&mImageAddr)->invalidate();
    reinterpret_cast<GPUMemAddrBase*>(&mMipAddr)->invalidate();
    initializeSize_(width, height, depth);
    setMipLevelNum_(mip_level_num, true);
}

void TextureData::setMipLevelNum_(u32 mip_level_num, bool calc_size) {
    if (mSurface.mTextureType == u16(TextureType::cTextureType_2D_Array) ||
        mSurface.mTextureType == u16(TextureType::cTextureType_2D_MSAA)) {
        mSurface.mMipLevelNum = 1;
    } else {
        // A texture has at least one mip level and at most as many as its size allows.
        mSurface.mMipLevelNum = static_cast<u8>(sead::Mathi::clamp(
            static_cast<s32>(mip_level_num), 1, static_cast<s32>(mMipLevelNumMax)));
    }

    if (calc_size)
        mSurface.calcSizeAndAlignment();
}

s32 TextureData::getMinSlice_() const {
    if (mSurface.mTextureType == u16(TextureType::cTextureType_1D_Array) ||
        mSurface.mTextureType == u16(TextureType::cTextureType_CubeMap_Array))
        return mSurface.mDepth;
    if (mSurface.mTextureType == u16(TextureType::cTextureType_2D_MSAA))
        return mSurface.mDepth;
    return 1;
}

u32 TextureData::calcMipByteSize(u32 mip_level) const {
    if (mip_level != 0)
        return 0;

    return mSurface.mStorageSize;
}

bool TextureData::isCompressedFormat() const {
    return TextureFormatInfo::isCompressed(static_cast<TextureFormat>(mTextureFormat));
}

bool TextureData::isDepthFormat() const {
    return static_cast<u32>(mTextureFormat) -
               static_cast<u32>(TextureFormat::cTextureFormat_Depth_16) <
           4;
}

bool TextureData::hasStencil() const {
    return static_cast<u32>(mTextureFormat) -
               static_cast<u32>(TextureFormat::cTextureFormat_Depth_24_uNorm_Stencil_8) <
           2;
}

void TextureData::flushCPUCache() const {
    if (mImageAddr.isValid()) {
        // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
        const GPUMemAddrBase image_addr(*reinterpret_cast<const GPUMemAddrBase*>(&mImageAddr), 0);
        image_addr.flushCPUCache(mSurface.mStorageSize);
    }

    if (mMipAddr.isValid()) {
        const GPUMemAddrBase mip_addr(*reinterpret_cast<const GPUMemAddrBase*>(&mMipAddr), 0);
        mip_addr.flushCPUCache(mSurface.mMipSize);
    }
}

// Kept out of line so that shareImagePtr goes through the function, as the original does.
__attribute__((noinline)) void TextureData::setImagePtr(GPUMemVoidAddr image_addr, u32 flags) {
    const GPUMemVoidAddr old_addr = mImageAddr;
    mImageAddr = image_addr;

    if (flags & 1) {
        mTexture.releaseTexture();
        return;
    }

    // Nothing changed, so the registered texture is still valid.
    if (old_addr.mMemoryPool == mImageAddr.mMemoryPool &&
        old_addr.mAlignmentAddr == mImageAddr.mAlignmentAddr &&
        old_addr.mAddress == mImageAddr.mAddress)
        return;

    if (mImageAddr.mMemoryPool == nullptr) {
        mTexture.releaseTexture();
        return;
    }

    NVNmemoryPool* pool = static_cast<NVNmemoryPool*>(mImageAddr.mMemoryPool);
    const u32 offset = mImageAddr.mAlignmentAddr;
    NVNtextureBuilder builder;
    NVNtexture texture;
    memset(&texture, 0, sizeof(texture));
    mSurface.setupNVNtextureBuilder(&builder);
    nvnTextureBuilderSetStorage(&builder, pool, offset);
    nvnTextureInitialize(&texture, &builder);
    if (!mTexture.registerTexture(&texture, nullptr, mDebugLabel, true))
        nvnTextureFinalize(&texture);
}

// NON_MATCHING: the compiler copies the three fields of the by-value address argument in a
// different order, so the load and store instructions are interleaved differently.
void TextureData::shareImagePtr(const TextureData& other) {
    setImagePtr(other.mImageAddr, 0);
}

void TextureData::invalidateGPUWriteCache(DrawContext* draw_context) const {
    driver::NVNMgr::instance()->nvnCommandBufferBarrier(draw_context,
                                                        driver::NVNMgr::Barrier_Texture);
}

// NON_MATCHING: the same setup and drawing calls are emitted, but the compiler places the mip
// scale temporary in a different stack slot, materialises the render buffer physical area with
// floating-point min/max selects instead of integer ones, and schedules the sampler, viewport
// and render target updates differently.
void TextureData::generateMipMap(DrawContext* draw_context) const {
    if (mSurface.mMipLevelNum <= 1)
        return;

    RenderBuffer render_buffer;
    RenderTargetColor render_target_color(*this, 0, 0);
    TextureSampler texture_sampler(*this);

    // The source level is sampled directly, not filtered into the next one.
    texture_sampler.mSamplerObject.mMipFilter = 0;
    texture_sampler.setDirtyFlag(4);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    for (u32 mip_level = 1; mip_level < mSurface.mMipLevelNum; mip_level++) {
        const s32 prev_mip_level = static_cast<s32>(mip_level) - 1;
        const s32 width = sead::Mathi::max(s32(mSurface.mWidth >> mip_level), 1);
        const s32 height = sead::Mathi::max(getMinHeight_(), s32(mSurface.mHeight >> mip_level));
        const s32 slice_num = sead::Mathi::max(getMinSlice_(), s32(mSurface.mDepth >> mip_level));

        // Sample only the level the pass draws from.
        texture_sampler.mSamplerObject.mLodClampMin = static_cast<f32>(prev_mip_level);
        texture_sampler.mSamplerObject.mLodClampMax = static_cast<f32>(prev_mip_level);
        texture_sampler.mSamplerObject.mLodBias = 0.0f;
        texture_sampler.setDirtyFlag(8);

        render_buffer.setVirtualSize(
            sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));
        render_buffer.setPhysicalArea(0.0f, 0.0f, static_cast<f32>(width),
                                      static_cast<f32>(height));

        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);

        const sead::Vector2f mip_scale(
            static_cast<f32>(width) /
                static_cast<f32>(sead::Mathu::max(static_cast<u32>(mSurface.mWidth), 1u)),
            static_cast<f32>(height) /
                static_cast<f32>(sead::Mathu::max(static_cast<u32>(getMinHeight_()),
                                                  static_cast<u32>(mSurface.mHeight))));

        for (s32 array_slice = 0; array_slice < slice_num; array_slice++) {
            if (render_target_color.mArraySlice != array_slice) {
                render_target_color.mFlags.fetchOr(2);
                render_target_color.mArraySlice = static_cast<u16>(array_slice);
            }
            if (render_target_color.mMipLevel != mip_level) {
                render_target_color.mFlags.fetchOr(1);
                render_target_color.mMipLevel = static_cast<u8>(mip_level);
            }

            render_buffer.bind(draw_context);

            switch (static_cast<TextureType>(mSurface.mTextureType)) {
            case TextureType::cTextureType_2D:
                utl::ImageFilter2D::drawTextureMipLevel(draw_context, texture_sampler, viewport,
                                                        static_cast<f32>(prev_mip_level), mip_scale,
                                                        sead::Vector2f::zero);
                break;
            case TextureType::cTextureType_3D:
                utl::ImageFilter2D::drawTexture3D(
                    draw_context, texture_sampler, viewport,
                    static_cast<f32>(array_slice) / static_cast<f32>(slice_num), mip_scale,
                    sead::Vector2f::zero, static_cast<f32>(prev_mip_level));
                break;
            case TextureType::cTextureType_1D_Array:
                utl::ImageFilter2D::drawTexture2DArray(draw_context, texture_sampler, viewport,
                                                       array_slice, mip_scale, sead::Vector2f::zero,
                                                       static_cast<f32>(prev_mip_level));
                break;
            case TextureType::cTextureType_CubeMap_Array:
                utl::ImageFilter2D::drawTextureCubeArray(
                    draw_context, texture_sampler, viewport, array_slice, mip_scale,
                    sead::Vector2f::zero, static_cast<f32>(prev_mip_level));
                break;
            default:
                break;
            }
        }

        render_target_color.invalidateGPUCache(draw_context);
    }
}

// NON_MATCHING: the same copy regions, texture views and copy command are built, but the fields of
// the two regions are computed in a different order and the registers holding them differ.
void TextureData::copyTo(DrawContext* draw_context, const TextureData* dst, s32 array_slice,
                         s32 mip_level) const {
    NVNcopyRegion region;
    region.xoffset = 0;
    region.yoffset = 0;
    region.zoffset = array_slice;
    region.width = sead::Mathi::max(s32(mSurface.mWidth >> mip_level), 1);
    region.height = sead::Mathi::max(getMinHeight_(), s32(mSurface.mHeight >> mip_level));
    region.depth = 1;

    NVNcopyRegion dst_region;
    dst_region.xoffset = 0;
    dst_region.yoffset = 0;
    dst_region.zoffset = array_slice;
    dst_region.width = sead::Mathi::max(s32(dst->mSurface.mWidth >> mip_level), 1);
    dst_region.height =
        sead::Mathi::max(dst->getMinHeight_(), s32(dst->mSurface.mHeight >> mip_level));
    dst_region.depth = 1;

    NVNtextureView view;
    nvnTextureViewSetDefaults(&view);
    nvnTextureViewSetLevels(&view, mip_level, 1);

    NVNtextureView dst_view;
    nvnTextureViewSetDefaults(&dst_view);
    nvnTextureViewSetLevels(&dst_view, mip_level, 1);

    nvnCommandBufferCopyTextureToTexture(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        reinterpret_cast<const NVNtexture*>(&mTexture), &view, &region,
        reinterpret_cast<const NVNtexture*>(&dst->mTexture), &dst_view, &dst_region,
        NVN_COPY_FLAGS_NONE);
}

// NON_MATCHING: the same copy regions, texture views and copy command are built, but the fields of
// the two regions are computed in a different order and the registers holding them differ.
void TextureData::copyTo(DrawContext* draw_context, const TextureData* dst, s32 dst_array_slice,
                         s32 dst_mip_level, s32 array_slice, s32 mip_level) const {
    NVNcopyRegion region;
    region.xoffset = 0;
    region.yoffset = 0;
    region.zoffset = array_slice;
    region.width = sead::Mathi::max(s32(mSurface.mWidth >> mip_level), 1);
    region.height = sead::Mathi::max(getMinHeight_(), s32(mSurface.mHeight >> mip_level));
    region.depth = 1;

    NVNcopyRegion dst_region;
    dst_region.xoffset = 0;
    dst_region.yoffset = 0;
    dst_region.zoffset = dst_array_slice;
    dst_region.width = sead::Mathi::max(s32(dst->mSurface.mWidth >> dst_mip_level), 1);
    dst_region.height =
        sead::Mathi::max(dst->getMinHeight_(), s32(dst->mSurface.mHeight >> dst_mip_level));
    dst_region.depth = 1;

    NVNtextureView view;
    nvnTextureViewSetDefaults(&view);
    nvnTextureViewSetLevels(&view, mip_level, 1);

    NVNtextureView dst_view;
    nvnTextureViewSetDefaults(&dst_view);
    nvnTextureViewSetLevels(&dst_view, dst_mip_level, 1);

    nvnCommandBufferCopyTextureToTexture(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        reinterpret_cast<const NVNtexture*>(&mTexture), &view, &region,
        reinterpret_cast<const NVNtexture*>(&dst->mTexture), &dst_view, &dst_region,
        NVN_COPY_FLAGS_NONE);
}

void TextureData::compressTo(DrawContext* draw_context, const TextureData* dst, s32 array_slice,
                             s32 mip_level) const {
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    CompressToWork work(*this);
    work.mDstTexture = dst;
    work.mDstArraySlice = array_slice;
    work.mDstMipLevel = mip_level;
    work.mSrcArraySlice = array_slice;
    work.mSrcMipLevel = mip_level;
    compressTo_(draw_context, work, false);
}

void TextureData::compressToAll(DrawContext* draw_context, const TextureData* dst) const {
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    CompressToWork work(*this);
    work.mDstTexture = dst;

    // Only the mip levels both textures have can be compressed.
    const TextureData* fewer_mip_levels =
        mSurface.mMipLevelNum < dst->mSurface.mMipLevelNum ? this : dst;
    const u32 mip_level_num = fewer_mip_levels->mSurface.mMipLevelNum;
    for (u32 mip_level = 0; mip_level != mip_level_num; mip_level++) {
        work.mDstMipLevel = mip_level;
        work.mSrcMipLevel = mip_level;

        const s32 src_slice_num =
            sead::Mathi::max(getMinSlice_(), s32(mSurface.mDepth >> mip_level));
        const s32 dst_slice_num =
            sead::Mathi::max(dst->getMinSlice_(), s32(dst->mSurface.mDepth >> mip_level));
        const u32 slice_num =
            sead::Mathu::min(static_cast<u32>(src_slice_num), static_cast<u32>(dst_slice_num));
        for (u32 array_slice = 0; array_slice < slice_num; array_slice++) {
            work.mDstArraySlice = array_slice;
            work.mSrcArraySlice = array_slice;
            compressTo_(draw_context, work, false);
        }
    }
}

void TextureData::compressToAllHQ(DrawContext* draw_context, const TextureData* dst) const {
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    CompressToWork work(*this);
    work.mDstTexture = dst;

    // Only the mip levels both textures have can be compressed.
    const TextureData* fewer_mip_levels =
        mSurface.mMipLevelNum < dst->mSurface.mMipLevelNum ? this : dst;
    const u32 mip_level_num = fewer_mip_levels->mSurface.mMipLevelNum;
    for (u32 mip_level = 0; mip_level != mip_level_num; mip_level++) {
        work.mDstMipLevel = mip_level;
        work.mSrcMipLevel = mip_level;

        const s32 src_slice_num =
            sead::Mathi::max(getMinSlice_(), s32(mSurface.mDepth >> mip_level));
        const s32 dst_slice_num =
            sead::Mathi::max(dst->getMinSlice_(), s32(dst->mSurface.mDepth >> mip_level));
        const u32 slice_num =
            sead::Mathu::min(static_cast<u32>(src_slice_num), static_cast<u32>(dst_slice_num));
        for (u32 array_slice = 0; array_slice < slice_num; array_slice++) {
            work.mDstArraySlice = array_slice;
            work.mSrcArraySlice = array_slice;
            compressTo_(draw_context, work, true);
        }
    }
}

// NON_MATCHING: only the order in which the loop bounds are loaded and clamped before the first
// pass differs; the same passes with the same clamped mip levels and array slices are issued.
void TextureData::compressToForce(DrawContext* draw_context, const TextureData* dst, s32 slice_num,
                                  s32 mip_level_num, s32 dst_array_slice, s32 dst_mip_level,
                                  s32 src_array_slice, s32 src_mip_level) const {
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    CompressToWork work(*this);
    work.mDstTexture = dst;

    const s32 dst_slice_num =
        sead::Mathu::max(static_cast<u32>(dst->getMinSlice_()), u32(dst->mSurface.mDepth));
    const s32 src_slice_num =
        sead::Mathu::max(static_cast<u32>(getMinSlice_()), u32(mSurface.mDepth));
    const s32 dst_mip_level_max = dst->mSurface.mMipLevelNum - 1;
    const s32 src_mip_level_max = mSurface.mMipLevelNum - 1;

    for (s32 i = 0; i < mip_level_num; i++) {
        work.mDstMipLevel = sead::Mathi::clamp(i + dst_mip_level, 0, dst_mip_level_max);
        work.mSrcMipLevel = sead::Mathi::clamp(i + src_mip_level, 0, src_mip_level_max);

        for (s32 j = 0; j < slice_num; j++) {
            work.mDstArraySlice = sead::Mathi::clamp(dst_array_slice + j, 0, dst_slice_num - 1);
            work.mSrcArraySlice = sead::Mathi::clamp(src_array_slice + j, 0, src_slice_num - 1);
            compressTo_(draw_context, work, false);
        }
    }
}

// NON_MATCHING: the stack slots of the texture view and of the render target view arrays are laid
// out differently and the switch jump table is arranged differently, which also costs one more
// saved register; the same view, render targets, frame buffer and filter draw are set up with the
// same arguments.
void TextureData::compressTo_(DrawContext* draw_context, const CompressToWork& work,
                              bool high_quality) const {
    const s32 width =
        sead::Mathi::max(s32(work.mDstTexture->mSurface.mWidth >> work.mDstMipLevel), 1);
    const s32 height =
        sead::Mathi::max(work.mDstTexture->getMinHeight_(),
                         s32(work.mDstTexture->mSurface.mHeight >> work.mDstMipLevel));

    // The destination is compressed through a view of it in the uncompressed format the compressor
    // shader writes for its BC format.
    TextureFormat view_format;
    utl::ImageFilter2D::TextureCompressType compress_type;
    switch (static_cast<TextureFormat>(work.mDstTexture->mTextureFormat)) {
    case TextureFormat::cTextureFormat_BC1_uNorm:
    case TextureFormat::cTextureFormat_BC1_SRGB:
        view_format = TextureFormat::cTextureFormat_R16_G16_B16_A16_uInt;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC1;
        break;
    case TextureFormat::cTextureFormat_BC2_uNorm:
    case TextureFormat::cTextureFormat_BC2_SRGB:
    case TextureFormat::cTextureFormat_BC7_uNorm:
    case TextureFormat::cTextureFormat_BC7_SRGB:
        return;
    case TextureFormat::cTextureFormat_BC3_uNorm:
    case TextureFormat::cTextureFormat_BC3_SRGB:
        view_format = TextureFormat::cTextureFormat_R32_G32_B32_A32_uInt;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC3;
        break;
    case TextureFormat::cTextureFormat_BC4_uNorm:
        view_format = TextureFormat::cTextureFormat_R16_G16_B16_A16_uInt;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC4;
        break;
    case TextureFormat::cTextureFormat_BC4_sNorm:
        view_format = TextureFormat::cTextureFormat_R16_G16_B16_A16_uInt;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC4_SNorm;
        break;
    case TextureFormat::cTextureFormat_BC5_uNorm:
        view_format = TextureFormat::cTextureFormat_R32_G32_B32_A32_uInt;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC5;
        break;
    case TextureFormat::cTextureFormat_BC5_sNorm:
        view_format = TextureFormat::cTextureFormat_R32_G32_B32_A32_uInt;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC5_SNorm;
        break;
    default:
        view_format = TextureFormat::cTextureFormat_Invalid;
        compress_type = utl::ImageFilter2D::cTextureCompressType_BC1;
        break;
    }

    // The compressor draws one quad per 4x4 block of the mip level, so the pass renders into a
    // target that has one pixel per block of the destination mip level.
    const u32 block_num_x =
        ((static_cast<u32>(width) + (4 - static_cast<u32>(width) % 4) % 4) << work.mDstMipLevel) >>
        2;
    const u32 block_num_y = ((static_cast<u32>(height) + (4 - static_cast<u32>(height) % 4) % 4)
                             << work.mDstMipLevel) >>
                            2;

    NVNtextureView view;
    nvnTextureViewSetDefaults(&view);
    nvnTextureViewSetTarget(&view,
                            static_cast<NVNtextureTarget>(work.mDstTexture->mSurface.mTextureType));
    nvnTextureViewSetFormat(&view, detail::TextureDataUtil::convFormatAGLToDriver(view_format));
    nvnTextureViewSetLevels(&view, work.mDstMipLevel, 1);
    nvnTextureViewSetLayers(&view, work.mDstArraySlice, 1);

    const NVNtextureView* color_views[] = {&view};
    const NVNtexture* color_targets[] = {
        reinterpret_cast<const NVNtexture*>(&work.mDstTexture->mTexture)};
    nvnCommandBufferSetRenderTargets(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                     1, color_targets, color_views, nullptr, nullptr);

    const sead::Vector2f frame_buffer_size(static_cast<f32>(block_num_x >> work.mDstMipLevel),
                                           static_cast<f32>(block_num_y >> work.mDstMipLevel));
    work.mpRenderBuffer->setVirtualSize(frame_buffer_size);
    work.mpRenderBuffer->setPhysicalArea(0, 0, frame_buffer_size.x, frame_buffer_size.y);

    sead::Viewport viewport(*work.mpRenderBuffer);
    viewport.apply(draw_context, *work.mpRenderBuffer);

    if (high_quality)
        utl::ImageFilter2D::drawBCHQ(draw_context, work.mTextureSampler, work.mSrcMipLevel,
                                     work.mSrcArraySlice, compress_type);
    else
        utl::ImageFilter2D::drawBC(draw_context, work.mTextureSampler, work.mSrcMipLevel,
                                   work.mSrcArraySlice, compress_type);

    draw_context->barrierTexture(7);
}

void TextureData::updateNVNtexture() {
    NVNmemoryPool* pool = static_cast<NVNmemoryPool*>(mImageAddr.mMemoryPool);
    if (pool == nullptr)
        return;

    const u32 offset = mImageAddr.mAlignmentAddr;
    NVNtextureBuilder builder;
    NVNtexture texture;
    memset(&texture, 0, sizeof(texture));
    mSurface.setupNVNtextureBuilder(&builder);
    nvnTextureBuilderSetStorage(&builder, pool, offset);
    nvnTextureInitialize(&texture, &builder);
    if (!mTexture.registerTexture(&texture, nullptr, mDebugLabel, true))
        nvnTextureFinalize(&texture);
}

void TextureData::updateNVNtextureView(const NVNtextureView* texture_view) {
    mTexture.registerTexture(nullptr, texture_view, mDebugLabel, true);
}

void TextureData::initializeNVNtextureBuilder(NVNtextureBuilder* builder) const {
    mSurface.setupNVNtextureBuilder(builder);
}

// The NVN port does not need to convert the format; the functions are kept for the callers that
// switch between the SRGB and UNorm views of a texture.
void TextureData::forceChangeUNormToSRGB() {}

void TextureData::forceChangeSRGBToUNorm() {}

// NON_MATCHING: the compiler emits a call to the out-of-line CompSel constructor whose stores
// setDefault overwrites immediately; the original only keeps the setDefault call.
void TextureData::setCompSelDefault() {
    detail::CompSel comp_sel;
    comp_sel.setDefault(static_cast<TextureFormat>(mTextureFormat));
    mSurface.mCompSel = comp_sel;
    updateNVNtexture();
}

// NON_MATCHING: register allocation, instruction scheduling and stack frame layout only; the
// component selections are packed into the same word and stored at the same offset.
void TextureData::setCompSel(TextureCompSel comp_sel0, TextureCompSel comp_sel1,
                             TextureCompSel comp_sel2, TextureCompSel comp_sel3) {
    detail::CompSel comp_sel;
    comp_sel.mCompSel0 = static_cast<u8>(comp_sel0);
    comp_sel.mCompSel1 = static_cast<u8>(comp_sel1);
    comp_sel.mCompSel2 = static_cast<u8>(comp_sel2);
    comp_sel.mCompSel3 = static_cast<u8>(comp_sel3);
    mSurface.mCompSel = comp_sel;
    updateNVNtexture();
}

void TextureData::setDebugLabel(const sead::SafeString& debug_label) {
    mDebugLabel = debug_label.cstr();
}

sead::SafeString TextureData::getDebugLabel() const {
    return sead::SafeString(mDebugLabel);
}

}  // namespace agl
