#include "environment/aglCubeMap.h"

#include <nvn/nvn.h>
#include <basis/seadNew.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMatrix.h>

#include "common/aglDrawContext.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglGraphicsContextFields.h"
#include "utility/aglDevTools.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"

namespace agl::env {

namespace {

// The debug preview fills the face viewport; the colour texture is drawn at twice the face size,
// so the original scales it down with a 2x identity matrix for both preview modes.
const sead::Matrix34f cDrawMatrix[2] = {
    sead::Matrix34f(2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f),
    sead::Matrix34f(2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f),
};

}  // namespace

CubeMap::CubeMap()
    : mCubeMapIndex(0xffffffff), mFace(0xffffffff), mMipLevel(0xffffffff),
      mPreDrawSize(0xffffffff) {
    mTextureData.setDebugLabel("agl::env::CubeMap");
}

CubeMap::~CubeMap() {
    releaseGPUMem_();
}

void CubeMap::initialize(sead::Heap* heap, TextureFormat format, u32 size, u32 mip_level_num) {
    releaseGPUMem_();

    mTextureData.initialize_(TextureType::cTextureType_CubeMap_Array, format, size, size, 6,
                             mip_level_num, TextureAttribute(0), MultiSampleType(0), true);

    const u32 storage_size = mTextureData.mSurface.mStorageSize;
    if (storage_size != 0) {
        const s32 alignment = static_cast<s32>(mTextureData.mSurface.mAlignment);
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(storage_size, heap, alignment, MemoryAttribute::Default);
        mImageAddr = GPUMemAddrBase(*block, 0);
    }
    const u32 mip_size = mTextureData.mSurface.mMipSize;
    if (mip_size != 0) {
        const s32 alignment = static_cast<s32>(mTextureData.mSurface.mAlignment);
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(mip_size, heap, alignment, MemoryAttribute::Default);
        mMipAddr = GPUMemAddrBase(*block, 0);
    }

    initialize_();
    mFlags.set(cFlagOwnsGPUMem);
}

void CubeMap::initialize(GPUMemVoidAddr addr, [[maybe_unused]] u32 offset, TextureFormat format,
                         u32 size, u32 mip_level_num) {
    releaseGPUMem_();

    mTextureData.initialize_(TextureType::cTextureType_CubeMap_Array, format, size, size, 6,
                             mip_level_num, TextureAttribute(0), MultiSampleType(0), true);

    // GPUMemVoidAddr and GPUMemAddrBase describe the same address, and the image is laid out as the
    // aligned image followed by its aligned mip levels in the block the address points at.
    GPUMemVoidAddr gpu_addr;
    gpu_addr.mMemoryPool = addr.mMemoryPool;
    gpu_addr.mAlignmentAddr = addr.mAlignmentAddr;
    gpu_addr.mAddress = addr.mAddress;
    GPUMemAddrBase& addr_base = *reinterpret_cast<GPUMemAddrBase*>(&gpu_addr);
    if (mTextureData.mSurface.mStorageSize != 0) {
        addr_base.roundUp(static_cast<int>(mTextureData.mSurface.mAlignment));
        mImageAddr = addr_base;
        gpu_addr.mAlignmentAddr += mTextureData.mSurface.mStorageSize;
    }
    if (mTextureData.mSurface.mMipSize != 0) {
        addr_base.roundUp(static_cast<int>(mTextureData.mSurface.mAlignment));
        mMipAddr = addr_base;
        gpu_addr.mAlignmentAddr += mTextureData.mSurface.mMipSize;
    }

    initialize_();
    mFlags.set(cFlagExternalGPUMem);
}

void CubeMap::initialize(sead::Heap* heap, TextureFormat format, u32 size, u32 cube_map_num,
                         u32 mip_level_num) {
    releaseGPUMem_();

    mTextureData.initializeCubeMapArray(format, size, size, cube_map_num, mip_level_num,
                                        TextureAttribute(0));

    const u32 storage_size = mTextureData.mSurface.mStorageSize;
    if (storage_size != 0) {
        const s32 alignment = static_cast<s32>(mTextureData.mSurface.mAlignment);
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(storage_size, heap, alignment, MemoryAttribute::Default);
        mImageAddr = GPUMemAddrBase(*block, 0);
    }
    const u32 mip_size = mTextureData.mSurface.mMipSize;
    if (mip_size != 0) {
        const s32 alignment = static_cast<s32>(mTextureData.mSurface.mAlignment);
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(mip_size, heap, alignment, MemoryAttribute::Default);
        mMipAddr = GPUMemAddrBase(*block, 0);
    }

    initialize_();
    mFlags.set(cFlagOwnsGPUMem | cFlagCubeMapArray);
}

void CubeMap::initialize(GPUMemVoidAddr addr, [[maybe_unused]] u32 offset, TextureFormat format,
                         u32 size, u32 cube_map_num, u32 mip_level_num) {
    releaseGPUMem_();

    mTextureData.initializeCubeMapArray(format, size, size, cube_map_num, mip_level_num,
                                        TextureAttribute(0));

    GPUMemVoidAddr gpu_addr;
    gpu_addr.mMemoryPool = addr.mMemoryPool;
    gpu_addr.mAlignmentAddr = addr.mAlignmentAddr;
    gpu_addr.mAddress = addr.mAddress;
    GPUMemAddrBase& addr_base = *reinterpret_cast<GPUMemAddrBase*>(&gpu_addr);
    if (mTextureData.mSurface.mStorageSize != 0) {
        addr_base.roundUp(static_cast<int>(mTextureData.mSurface.mAlignment));
        mImageAddr = addr_base;
        gpu_addr.mAlignmentAddr += mTextureData.mSurface.mStorageSize;
    }
    if (mTextureData.mSurface.mMipSize != 0) {
        addr_base.roundUp(static_cast<int>(mTextureData.mSurface.mAlignment));
        mMipAddr = addr_base;
        gpu_addr.mAlignmentAddr += mTextureData.mSurface.mMipSize;
    }

    initialize_();
    mFlags.set(cFlagExternalGPUMem | cFlagCubeMapArray);
}

// NON_MATCHING: the copies of the image and mip addresses use a different register allocation
// and store order; the logic is identical.
void CubeMap::initialize(const TextureData& texture_data) {
    releaseGPUMem_();

    mTextureData = texture_data;
    const GPUMemAddrBase image_addr =
        *reinterpret_cast<const GPUMemAddrBase*>(&mTextureData.mImageAddr);
    const GPUMemAddrBase mip_addr =
        *reinterpret_cast<const GPUMemAddrBase*>(&mTextureData.mMipAddr);
    mImageAddr = image_addr;
    mMipAddr = mip_addr;

    initialize_();

    // A source texture with more than six slices holds more than one cube map.
    const s32 slice_num = sead::Mathi::max(mTextureData.getMinSlice_(),
                                           static_cast<s32>(mTextureData.mSurface.mDepth));
    if (slice_num >= 7u)
        mFlags.reset(cFlagCubeMapArray);
}

// NON_MATCHING: the address of mImageAddr is materialized one instruction before the address
// temporary is stored; the loads and stores are scheduled in a different order.
void CubeMap::initialize_() {
    const GPUMemVoidAddr image_addr = mImageAddr.getVoidAddr();
    mTextureData.setImagePtr(image_addr, 0);
    mImageAddr.flushCPUCache(mTextureData.mSurface.mStorageSize);

    if (mMipAddr.isValid()) {
        const GPUMemVoidAddr mip_addr = mMipAddr.getVoidAddr();
        mTextureData.setMipPtr(mip_addr);
        mMipAddr.flushCPUCache(mTextureData.mSurface.mMipSize);
    }

    mTextureSampler.applyTextureData(mTextureData);
    mFlags.set(cFlagInitialized);
}

// NON_MATCHING: register allocation and instruction scheduling differ; the face size is kept in a
// different callee-saved register and the allocator singleton is reloaded. The logic is identical.
bool CubeMap::begin(DrawContext* draw_context, bool render_color, bool render_depth) {
    u32 face_size =
        static_cast<u32>(mTextureData.mSurface.mWidth) > 1 ? mTextureData.mSurface.mWidth : 1;
    mDepthAddr.invalidate();

    if (render_color) {
        // The colour target is rendered at twice the face size and downsampled when it is copied
        // into the cube map.
        mFlags.set(cFlagRenderColor);
        face_size *= 2;
        mpColorTexture = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "render_cubemap_color",
            static_cast<TextureFormat>(mTextureData.mTextureFormat), face_size, face_size, 1,
            nullptr, utl::DynamicTextureAllocator::AllocateType(0), true, false);
    } else {
        mpColorTexture = nullptr;
    }

    if (render_depth) {
        mpDepthTexture = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "render_cubemap_depth", TextureFormat::cTextureFormat_Depth_32, face_size,
            face_size, 1, reinterpret_cast<GPUMemVoidAddr*>(&mDepthAddr),
            utl::DynamicTextureAllocator::AllocateType(0), true, false);
        mFlags.set(cFlagBegan);
        if (mpDepthTexture != nullptr)
            mFlags.set(cFlagPrepared);
    } else {
        mpDepthTexture = nullptr;
        mFlags.set(cFlagBegan | cFlagPrepared);
    }

    mPreDrawSize = 0xffffffff;
    return mFlags.isOn(cFlagPrepared);
}

// NON_MATCHING: the GPU address temporaries get different stack slots and the copy register
// allocation differs; the logic is identical.
bool CubeMap::preDraw(DrawContext* draw_context, u32 cube_map_index, u32 face, u32 mip_level) {
    if (mFlags.isOff(cFlagPrepared))
        return false;

    const u32 mip_size = mTextureData.mSurface.mWidth >> mip_level;
    const u32 base_face_size = (mTextureData.mSurface.mWidth >> mip_level) > 1 ? mip_size : 1;
    const u32 face_size = base_face_size * (mFlags.isOn(cFlagRenderColor) ? 2 : 1);

    if (mFlags.isOff(cFlagPreDrew) || mPreDrawSize != face_size) {
        if (mpDepthTexture != nullptr) {
            mDepthTextureData.initialize_(
                TextureType::cTextureType_2D, TextureFormat::cTextureFormat_Depth_32, face_size,
                face_size, 1, 1, TextureAttribute(0), MultiSampleType(0), true);
            mDepthTextureData.setImagePtr(mpDepthTexture->mImageAddr, 0);
        }
        if (mpColorTexture != nullptr) {
            mColorTextureData.initialize_(
                TextureType::cTextureType_2D,
                static_cast<TextureFormat>(mpColorTexture->mTextureFormat), face_size, face_size, 1,
                1, static_cast<TextureAttribute>(mpColorTexture->mSurface.mAttribute),
                MultiSampleType(0), true);
            mColorTextureData.setImagePtr(mpColorTexture->mImageAddr, 0);
        }
    }

    mCubeMapIndex = cube_map_index;
    mFace = face;
    mMipLevel = mip_level;
    mPreDrawSize = face_size;

    if (mpColorTexture != nullptr) {
        if (mpDepthTexture != nullptr) {
            bindRenderBuffer(draw_context, &mColorTextureData, 0, 0, &mDepthTextureData,
                             mDepthAddr.getVoidAddr(), true);
        } else {
            bindRenderBuffer(draw_context, &mColorTextureData, 0, 0, nullptr, GPUMemVoidAddr(),
                             true);
        }
    } else {
        const u32 slice = cube_map_index * 6 + face;
        if (mpDepthTexture != nullptr) {
            bindRenderBuffer(draw_context, &mTextureData, mip_level, slice, &mDepthTextureData,
                             mDepthAddr.getVoidAddr(), true);
        } else {
            bindRenderBuffer(draw_context, &mTextureData, mip_level, slice, nullptr,
                             GPUMemVoidAddr(), true);
        }
    }

    mFlags.set(cFlagPreDrew);
    return true;
}

bool CubeMap::preDraw(DrawContext* draw_context, u32 face, u32 mip_level) {
    return preDraw(draw_context, 0, face, mip_level);
}

// NON_MATCHING: the hierarchical Z buffer comparison and the frame buffer area stores are
// scheduled in a different order; the logic is identical.
void CubeMap::bindRenderBuffer(DrawContext* draw_context, const TextureData* color_texture,
                               u32 mip_level, u32 array_slice, const TextureData* depth_texture,
                               GPUMemVoidAddr hi_z_addr, bool invalidate_gpu_cache) {
    const u32 mip_size = color_texture->mSurface.mWidth >> mip_level;
    const u32 size = (color_texture->mSurface.mWidth >> mip_level) > 1 ? mip_size : 1;
    const f32 size_f = static_cast<f32>(size);

    mRenderBuffer.setRenderTargetColorNullAll();
    mRenderBuffer.setRenderTargetDepth(nullptr);
    mRenderTargetColor.applyTextureData(*color_texture, mip_level, array_slice);
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    if (invalidate_gpu_cache)
        mRenderTargetColor.invalidateGPUCache(draw_context);

    if (depth_texture != nullptr) {
        mRenderTargetDepth.applyTextureData(*depth_texture, 0, 0);
        mRenderTargetDepth.setHiZBuffer(*reinterpret_cast<const GPUMemAddrBase*>(&hi_z_addr));
        mRenderBuffer.setRenderTargetDepth(&mRenderTargetDepth);
        if (invalidate_gpu_cache)
            mRenderTargetDepth.invalidateGPUCache(draw_context);
    }

    mRenderBuffer.setVirtualSize(sead::Vector2f(size_f, size_f));
    mRenderBuffer.setPhysicalArea(0.0f, 0.0f, size_f, size_f);
    mRenderBuffer.bind(draw_context);
}

// NON_MATCHING: the debug preview state and the frame buffer stores are scheduled in a different
// order; the logic is identical.
void CubeMap::postDraw(DrawContext* draw_context, bool flip) {
    if (mFlags.isOff(cFlagPrepared))
        return;

    if (mpColorTexture != nullptr) {
        mRenderTargetColor.invalidateGPUCache(draw_context);

        sead::GraphicsContext graphics_context;
        GraphicsContextFields& fields =
            *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
        TextureSampler texture_sampler;
        texture_sampler.applyTextureData(mColorTextureData);

        bindRenderBuffer(draw_context, &mTextureData, mMipLevel, mCubeMapIndex * 6 + mFace, nullptr,
                         GPUMemVoidAddr(), true);

        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE);
        graphics_context.setBlendEnable(0, false);
        graphics_context.apply(draw_context);

        sead::Viewport viewport(mRenderBuffer);
        viewport.apply(draw_context, mRenderBuffer);

        utl::DevTools::drawTexture(draw_context, texture_sampler, cDrawMatrix[flip & 1],
                                   sead::Matrix44f::ident, sead::Color4f::cWhite);

        mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    mCubeMapIndex = 0xffffffff;
    mFace = 0xffffffff;
    mMipLevel = 0xffffffff;
}

// NON_MATCHING: the zero GPU address temporary and the viewport get different stack slots and the
// stores are ordered differently; the logic is identical.
void CubeMap::clear(DrawContext* draw_context, u32 cube_map_index, const sead::Color4f& color) {
    for (u32 mip_level = 0; mip_level < mTextureData.mSurface.mMipLevelNum; ++mip_level) {
        for (u32 face = 0; face < 6; ++face) {
            const GPUMemVoidAddr addr = {nullptr, 0, 0};
            bindRenderBuffer(draw_context, &mTextureData, mip_level, cube_map_index * 6 + face,
                             nullptr, addr, false);

            if (face == 0) {
                sead::Viewport viewport(mRenderBuffer);
                viewport.apply(draw_context, mRenderBuffer);
            }

            sead::Viewport viewport(mRenderBuffer);
            mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor, color, 1.0f, 0,
                                    viewport, true);
        }
    }

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

void CubeMap::end(DrawContext* draw_context) {
    if (mFlags.isOff(cFlagBegan))
        return;

    mRenderTargetColor.invalidateGPUCache(draw_context);

    if (mpColorTexture != nullptr)
        utl::DynamicTextureAllocator::instance()->free(mpColorTexture);
    if (mpDepthTexture != nullptr)
        utl::DynamicTextureAllocator::instance()->free(mpDepthTexture);

    mpColorTexture = nullptr;
    mpDepthTexture = nullptr;

    mDepthAddr.invalidate();
    mFlags.reset(cFlagBegan | cFlagPreDrew | cFlagPrepared | cFlagRenderColor);
}

void CubeMap::renderToMipMapUnit(DrawContext* draw_context, const TextureSampler& src_sampler,
                                 const TextureSampler& temp_sampler, u32 src_cube_map_index,
                                 u32 src_mip_level, u32 dst_cube_map_index, u32 dst_mip_level,
                                 f32 blur_amount) {
    // Blur every face of the source cube map into the temporary cube map, one direction at a time.
    for (u32 face = 0; face < 6; ++face) {
        GPUMemVoidAddr addr;
        addr.mMemoryPool = nullptr;
        addr.mAlignmentAddr = 0;
        addr.mAddress = 0;
        bindRenderBuffer(draw_context, &temp_sampler.getTextureData(), 0, face, nullptr, addr,
                         false);
        if (face == 0) {
            sead::Viewport viewport(mRenderBuffer);
            viewport.apply(draw_context, mRenderBuffer);
        }
        utl::ImageFilter2D::drawCubemapGaussian(
            draw_context, src_sampler, src_cube_map_index, src_mip_level, face,
            utl::ImageFilter2D::BlurType::cBlurType_Y, blur_amount);
    }

    mRenderTargetColor.invalidateGPUCache(draw_context);

    // Combine the temporary cube map into the destination cube map and mip level.
    for (u32 face = 0; face < 6; ++face) {
        GPUMemVoidAddr addr;
        addr.mMemoryPool = nullptr;
        addr.mAlignmentAddr = 0;
        addr.mAddress = 0;
        bindRenderBuffer(draw_context, &mTextureData, dst_mip_level, dst_cube_map_index * 6 + face,
                         nullptr, addr, false);
        if (face == 0) {
            sead::Viewport viewport(mRenderBuffer);
            viewport.apply(draw_context, mRenderBuffer);
        }
        utl::ImageFilter2D::drawCubemapGaussian(draw_context, temp_sampler, 0, face,
                                                utl::ImageFilter2D::BlurType::cBlurType_XY,
                                                blur_amount);
    }

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

void CubeMap::renderToMipMapImpl(DrawContext* draw_context, const TextureSampler& sampler,
                                 u32 src_cube_map_index, u32 src_mip_level, u32 dst_cube_map_index,
                                 u32 dst_mip_level, f32 blur_amount, u32 blur_iteration_num) {
    TextureSampler temp_sampler;

    // The temporary cube map is only blurred, so it is sampled with a linear filter and without mip
    // map filtering.
    temp_sampler.setCubeMapMode(sampler.isCubeMapMode());
    temp_sampler.setDirtyFlag(0x40);
    temp_sampler.mSamplerObject.mMagFilter = 1;
    temp_sampler.mSamplerObject.mMinFilter = 1;
    temp_sampler.mSamplerObject.mMipFilter = 0;
    temp_sampler.setDirtyFlag(4);

    const u32 size = sead::Mathi::max(sampler.getTextureData().mSurface.mWidth >> src_mip_level, 1);
    TextureData* texture = utl::DynamicTextureAllocator::instance()->allocCube(
        draw_context, "cubemap_gaussian", static_cast<TextureFormat>(mTextureData.mTextureFormat),
        size, 1, nullptr, utl::DynamicTextureAllocator::AllocateType(0), true, false);
    temp_sampler.applyTextureData(*texture);

    renderToMipMapUnit(draw_context, sampler, temp_sampler, src_cube_map_index, src_mip_level,
                       dst_cube_map_index, dst_mip_level, blur_amount);
    utl::DynamicTextureAllocator::instance()->free(texture);

    // Each further iteration blurs the destination level through the temporary cube map again.
    if (blur_iteration_num >= 2) {
        const u32 dst_size =
            sead::Mathi::max(mTextureSampler.getTextureData().mSurface.mWidth >> dst_mip_level, 1);
        texture = utl::DynamicTextureAllocator::instance()->allocCube(
            draw_context, "cubemap_gaussian",
            static_cast<TextureFormat>(mTextureData.mTextureFormat), dst_size, 1, nullptr,
            utl::DynamicTextureAllocator::AllocateType(0), true, false);
        temp_sampler.applyTextureData(*texture);

        for (u32 i = 1; i < blur_iteration_num; ++i) {
            renderToMipMapUnit(draw_context, mTextureSampler, temp_sampler, dst_cube_map_index,
                               dst_mip_level, dst_cube_map_index, dst_mip_level, blur_amount);
        }

        utl::DynamicTextureAllocator::instance()->free(texture);
    }
}

void CubeMap::renderToMipMap(DrawContext* draw_context, const TextureSampler& sampler,
                             u32 src_mip_level, u32 dst_mip_level, u32 blur_iteration_num,
                             f32 blur_amount) {
    renderToMipMap(draw_context, sampler, 0, src_mip_level, 0, dst_mip_level, blur_iteration_num,
                   blur_amount);
}

// NON_MATCHING: the same instructions are emitted, but the saved sampler state is loaded and
// spilled in a different order and the blur amount selected from the iteration count is evaluated
// just before the call instead of before the graphics context is applied; the logic is identical.
void CubeMap::renderToMipMap(DrawContext* draw_context, const TextureSampler& sampler,
                             u32 src_cube_map_index, u32 src_mip_level, u32 dst_cube_map_index,
                             u32 dst_mip_level, u32 blur_iteration_num, f32 blur_amount) {
    // The filter renders without depth testing, blending or culling.
    const f32 prev_lod_clamp_min = mTextureSampler.mSamplerObject.mLodClampMin;
    const u8 mip_level_num = mTextureData.mSurface.mMipLevelNum;
    const f32 prev_lod_clamp_max = mTextureSampler.mSamplerObject.mLodClampMax;
    const f32 prev_lod_bias = mTextureSampler.mSamplerObject.mLodBias;
    const u8 prev_min_filter = mTextureSampler.mSamplerObject.mMinFilter;
    const u8 prev_mag_filter = mTextureSampler.mSamplerObject.mMagFilter;
    const u8 prev_mip_filter = mTextureSampler.mSamplerObject.mMipFilter;

    const f32 blur = blur_iteration_num == 0 ? 0.0f : blur_amount;

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    GraphicsContextFields& fields = *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
    fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE);
    graphics_context.apply(draw_context);

    // The filter samples the cube map with trilinear filtering and without a LOD bias. The three
    // LOD settings are flagged on the sampler one at a time.
    mTextureSampler.mSamplerObject.mLodClampMin = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodClampMax = static_cast<f32>(mip_level_num);
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodBias = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 2;
    mTextureSampler.setDirtyFlag(4);

    renderToMipMapImpl(draw_context, sampler, src_cube_map_index, src_mip_level, dst_cube_map_index,
                       dst_mip_level, blur, blur_iteration_num == 0 ? 1 : blur_iteration_num);

    mTextureSampler.mSamplerObject.mLodClampMin = prev_lod_clamp_min;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodClampMax = prev_lod_clamp_max;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodBias = prev_lod_bias;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = prev_mag_filter;
    mTextureSampler.mSamplerObject.mMinFilter = prev_min_filter;
    mTextureSampler.mSamplerObject.mMipFilter = prev_mip_filter;
    mTextureSampler.setDirtyFlag(4);
}

// NON_MATCHING: the same instructions are emitted, but the saved sampler state is loaded in a
// different order, the last generated level is computed later, and the loop's exit test is a
// less-than comparison instead of an inequality test; the logic is identical.
void CubeMap::generateMipMapArray(DrawContext* draw_context, u32 cube_map_index, u32 mip_level,
                                  u32 mip_level_num, u32 blur_iteration_num, f32 blur_amount,
                                  bool cube_map_mode) {
    const u8 mip_level_count = mTextureData.mSurface.mMipLevelNum;
    if (mip_level_count <= mip_level)
        return;

    const f32 prev_lod_clamp_min = mTextureSampler.mSamplerObject.mLodClampMin;
    const f32 prev_lod_clamp_max = mTextureSampler.mSamplerObject.mLodClampMax;
    const f32 prev_lod_bias = mTextureSampler.mSamplerObject.mLodBias;
    const u8 prev_min_filter = mTextureSampler.mSamplerObject.mMinFilter;
    const u8 prev_mag_filter = mTextureSampler.mSamplerObject.mMagFilter;
    const u8 prev_mip_filter = mTextureSampler.mSamplerObject.mMipFilter;
    const bool prev_cube_map_mode = mTextureSampler.isCubeMapMode();
    const u32 end_mip_level = sead::Mathu::min(mip_level_count, mip_level_num);

    mTextureSampler.mSamplerObject.mLodClampMin = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodClampMax = static_cast<f32>(mip_level_count);
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodBias = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 1;
    mTextureSampler.setDirtyFlag(4);

    mTextureSampler.setCubeMapMode(cube_map_mode);
    mTextureSampler.setDirtyFlag(0x40);
    const f32 blur = blur_iteration_num == 0 ? 0.0f : blur_amount;
    const u32 iterations = blur_iteration_num == 0 ? 1 : blur_iteration_num;

    // The mip levels are generated without depth testing, blending or culling.
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    GraphicsContextFields& fields = *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
    fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE);
    graphics_context.apply(draw_context);

    for (u32 level = mip_level; level < end_mip_level; ++level) {
        renderToMipMapImpl(draw_context, mTextureSampler, cube_map_index, level - 1, cube_map_index,
                           level, blur, iterations);
    }

    mTextureSampler.mSamplerObject.mLodClampMin = prev_lod_clamp_min;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodClampMax = prev_lod_clamp_max;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodBias = prev_lod_bias;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = prev_mag_filter;
    mTextureSampler.mSamplerObject.mMinFilter = prev_min_filter;
    mTextureSampler.mSamplerObject.mMipFilter = prev_mip_filter;
    mTextureSampler.setDirtyFlag(4);
    mTextureSampler.setCubeMapMode(prev_cube_map_mode);
    mTextureSampler.setDirtyFlag(0x40);
}

void CubeMap::renderIrradiance(DrawContext* draw_context, u32 cube_map_index, u32 src_mip_level,
                               u32 dst_mip_level) {
    const u32 size = sead::Mathi::max(mTextureData.mSurface.mWidth >> src_mip_level, 1);

    // The irradiance filter walks the source face in steps of one texel of the quarter turn each
    // face covers.
    const f32 step = sead::Mathf::deg2rad(90.0f / static_cast<f32>(size));
    const sead::Vector3f irradiance_param(sead::Mathf::deg2rad(90.0f), step, step);

    const f32 prev_lod_clamp_min = mTextureSampler.mSamplerObject.mLodClampMin;
    const f32 prev_lod_clamp_max = mTextureSampler.mSamplerObject.mLodClampMax;
    const f32 prev_lod_bias = mTextureSampler.mSamplerObject.mLodBias;
    const u8 prev_min_filter = mTextureSampler.mSamplerObject.mMinFilter;
    const u8 prev_mag_filter = mTextureSampler.mSamplerObject.mMagFilter;
    const u8 prev_mip_filter = mTextureSampler.mSamplerObject.mMipFilter;
    const u8 mip_level_num = mTextureData.mSurface.mMipLevelNum;

    mTextureSampler.mSamplerObject.mLodClampMin = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodClampMax = static_cast<f32>(mip_level_num);
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodBias = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 2;
    mTextureSampler.setDirtyFlag(4);

    // Directions outside the source face read the border, which is transparent black.
    mTextureSampler.mSamplerObject.mWrapModeS = NVN_WRAP_MODE_CLAMP_TO_BORDER;
    mTextureSampler.mSamplerObject.mWrapModeT = NVN_WRAP_MODE_CLAMP_TO_BORDER;
    mTextureSampler.mSamplerObject.mWrapModeR = NVN_WRAP_MODE_CLAMP_TO_BORDER;
    mTextureSampler.setDirtyFlag(2);

    for (u32 face = 0; face < 6; ++face) {
        GPUMemVoidAddr addr;
        addr.mMemoryPool = nullptr;
        addr.mAlignmentAddr = 0;
        addr.mAddress = 0;
        bindRenderBuffer(draw_context, &mTextureData, dst_mip_level, cube_map_index * 6 + face,
                         nullptr, addr, false);

        sead::Viewport viewport(mRenderBuffer);
        viewport.apply(draw_context, mRenderBuffer);

        if (mFlags.isOn(cFlagCubeMapArray)) {
            utl::ImageFilter2D::drawCubemapIrradiance(draw_context, mTextureSampler, src_mip_level,
                                                      cube_map_index, face, irradiance_param);
        } else {
            utl::ImageFilter2D::drawCubemapIrradiance(draw_context, mTextureSampler, src_mip_level,
                                                      face, irradiance_param);
        }
    }

    mTextureSampler.mSamplerObject.mLodClampMin = prev_lod_clamp_min;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodClampMax = prev_lod_clamp_max;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mLodBias = prev_lod_bias;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = prev_mag_filter;
    mTextureSampler.mSamplerObject.mMinFilter = prev_min_filter;
    mTextureSampler.mSamplerObject.mMipFilter = prev_mip_filter;
    mTextureSampler.setDirtyFlag(4);

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

}  // namespace agl::env
