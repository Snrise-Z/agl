#include "lght/aglLocalLightMapObj.h"

#include <gfx/seadGraphicsContext.h>

#include "common/aglDrawContext.h"
#include "detail/aglRootNode.h"
#include "detail/aglUniformBlock.h"

namespace agl::lght {

// The local light maps are rendered into floating point colour targets. The original reads the
// format from memory, so it is a plain global rather than a constant.
TextureFormat localLightMapFormat = TextureFormat::cTextureFormat_R11_G11_B10_float;

LocalLightMapObj::CreateArg::CreateArg() : mLightMapSize(0x20), mMipLevelNum(0) {}

LocalLightMapObj::LocalLightMapObj() {
    mName.format("local_lightmap_%p", this);
    // Runs the string's termination pass so the hostio name is ready for display.
    mName.cstr();
    detail::RootNode::setNodeMeta(this, "Icon=LIGHT");
}

LocalLightMapObj::~LocalLightMapObj() {
    destroyBuffer();
}

void LocalLightMapObj::destroyBuffer() {
    if (mLightMapMemAddr.isValid()) {
        mLightMapMemAddr.deleteGPUMemBlock();
        mLightMapMemAddr.invalidate();
    }

    if (mSHMemAddr.isValid()) {
        mSHMemAddr.deleteGPUMemBlock();
        mSHMemAddr.invalidate();
    }

    mLightMapInfo.freeBuffer();
    mRenderBuffer.freeBuffer();
}

void LocalLightMapObj::initialize(const CreateArg& arg, sead::Heap* heap) {
    mMipLevelNum = arg.mMipLevelNum;

    // The two light map parameters of the model and the light map entries themselves.
    mLightMapInfo.tryAllocBuffer(2, heap);

    // One render buffer with a color render target per cube map face.
    mRenderBuffer.tryAllocBuffer(1, heap);

    initializeTexture_(arg.mLightMapSize, 1, heap);

    // The scalar light map parameters: the intensity and the mip level of each of the two light
    // maps the model uses and the value the spherical harmonics data is scaled with. The original
    // declares the scalar elements with the scalar type this header names Type_Bool.
    mBlock0.startDeclare(3, heap);
    mBlock0.declare_(UniformBlock::Type_Bool, 2, 0, 1);
    mBlock0.declare_(UniformBlock::Type_Bool, 2, 0, 1);
    mBlock0.declare_(UniformBlock::Type_Bool, 1, 0, 1);
    mBlock0.create(heap, 2, 1);

    mBlock1.startDeclare(1, heap);
    mBlock1.declare_(UniformBlock::Type_Vec4, SHUtil::kSHVec4Num, 0, 1);
    mBlock1.create(heap, 2, 1);
}

// NON_MATCHING: identical logic; the register allocation, the placement of the address temporaries
// on the stack and the scheduling of the memory block setup (the alignment load and the vtable
// store around the allocation) differ from the original, which also makes the frame larger.
void LocalLightMapObj::initializeTexture_(u32 size, s32 cube_map, sead::Heap* heap) {
    // The light map has one mip level for every mip level of the light probe data plus the two
    // levels the filtering reads.
    const u32 mip_level_num = mMipLevelNum + 2;

    if (cube_map >= 2)
        mTextureData.initializeCubeMapArray(localLightMapFormat, size, size, cube_map,
                                            mip_level_num, TextureAttribute());
    else
        mTextureData.initialize_(TextureType::cTextureType_CubeMap_Array, localLightMapFormat, size,
                                 size, 6, mip_level_num, TextureAttribute(), MultiSampleType(),
                                 true);

    const u32 storage_size = mTextureData.mSurface.mStorageSize;
    if (storage_size != 0) {
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(storage_size, heap, mTextureData.mSurface.mAlignment,
                            MemoryAttribute::Default);
        mLightMapMemAddr = GPUMemAddrBase(*block, 0);
    }

    const u32 mip_size = mTextureData.mSurface.mMipSize;
    if (mip_size != 0) {
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(mip_size, heap, mTextureData.mSurface.mAlignment,
                            MemoryAttribute::Default);
        mSHMemAddr = GPUMemAddrBase(*block, 0);
    }

    mTextureData.setImagePtr(mLightMapMemAddr.getVoidAddr(), 0);
    if (mSHMemAddr.isValid())
        mTextureData.setMipPtr(mSHMemAddr.getVoidAddr());

    mTextureData.flushCPUCache();
    mTextureData.setMipLevelNum_(mip_level_num, true);

    for (RenderBufferSet& set : mRenderBuffer) {
        for (s32 face = 0; face < 6; face++) {
            RenderTargetColor& target = set.mRenderTargetColor[face];
            target.setArraySlice(face);
            target.applyTextureData(mTextureData);
            target.setMipLevel(0);
            set.mRenderBuffer.setRenderTargetColor(face, &target);
        }
    }

    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 2;
    mTextureSampler.setDirtyFlag(4);
    mTextureSampler.applyTextureData(mTextureData);
}

bool LocalLightMapObj::setLightMapInfo(s32 index, s32 light_map_index, s32 mip_level,
                                       f32 intensity) {
    const LightMapInfo& info = mLightMapInfo[index];
    if (info.mLightMapIndex != light_map_index || info.mMipLevel != mip_level ||
        info.mIntensity != intensity) {
        mLightMapInfo[index].mLightMapIndex = static_cast<s8>(light_map_index);
        mLightMapInfo[index].mMipLevel = static_cast<s8>(mip_level);
        mLightMapInfo[index].mIntensity = intensity;
        return true;
    }

    return false;
}

bool LocalLightMapObj::setSHInfo(s32 index, s32 value, f32 intensity) {
    if (index != 0)
        return false;

    if (mSHInfoIndex != value || mSHInfoValue != intensity) {
        mSHInfoIndex = static_cast<s8>(value);
        mSHInfoValue = intensity;
        return true;
    }

    return false;
}

bool LocalLightMapObj::setSHFloatArray(s32 index, const f32* values, u32 num) {
    if (index != 0)
        return false;

    SHUtil::copy(&mSH.mCoeffs, values, num);
    return true;
}

void LocalLightMapObj::setBufferIndex(s32 buffer_index) {
    const u8 index = static_cast<u8>(buffer_index);

    mBlock0.mViewIndex = index;
    const GPUMemAddrBase addr0(mBlock0.mMemAddr, mBlock0.mViewStride * index * mBlock0.mStride);
    mBlock0.mGpuAddr = addr0.getAlignmentAddress();

    mBlock1.mViewIndex = index;
    const GPUMemAddrBase addr1(mBlock1.mMemAddr, mBlock1.mViewStride * index * mBlock1.mStride);
    mBlock1.mGpuAddr = addr1.getAlignmentAddress();
}

// NON_MATCHING: identical logic; the compiler stores the zero intensity before the branch instead
// of in both branches, spills the mip level instead of keeping it in a register across the first
// upload, and assigns the address temporaries to different stack slots than the original, so the
// instruction schedule and the frame size differ.
void LocalLightMapObj::updateGPU() const {
    mBlock0.dcbz(0);

    // The light map the object is assigned to and the mip level it is rendered with, one entry per
    // light map parameter.
    const u32 light_map_info_num = static_cast<u32>(mLightMapInfo.size());
    for (u32 i = 0; i != light_map_info_num; i++) {
        const LightMapInfo& info = mLightMapInfo[i];

        const f32 mip_level = static_cast<f32>(info.mMipLevel);
        f32 intensity = 0.0f;
        if (info.mLightMapIndex >= 0)
            intensity = info.mIntensity;

        mBlock0.setData_(mBlock0.mGpuAddr, 0, &intensity, i, 1);
        mBlock0.setData_(mBlock0.mGpuAddr, 1, &mip_level, i, 1);
    }

    const f32 sh_info = mSHInfoValue;
    mBlock0.setData_(mBlock0.mGpuAddr, 2, &sh_info, 0, 1);

    const GPUMemAddrBase addr0(mBlock0.mMemAddr,
                               mBlock0.mViewStride * mBlock0.mViewIndex * mBlock0.mStride);
    addr0.flushCPUCache(mBlock0.mSize);

    const u32 sh_vec4_num = SHUtil::getSHVec4ArraySize(mSH);
    sead::SafeArray<sead::Vector4f, SHUtil::kSHVec4Num> sh_vec4_array;
    SHUtil::getSHVec4Array(sh_vec4_array.getBufferPtr(), sh_vec4_num, mSH, mSHColor);

    mBlock1.dcbz(0);
    for (u32 i = 0; i < sh_vec4_num; i++)
        mBlock1.setData_(mBlock1.mGpuAddr, 0, &sh_vec4_array[i], static_cast<s32>(i), 1);

    const GPUMemAddrBase addr1(mBlock1.mMemAddr,
                               mBlock1.mViewStride * mBlock1.mViewIndex * mBlock1.mStride);
    addr1.flushCPUCache(mBlock1.mSize);
}

void LocalLightMapObj::applyGraphicsContext(agl::DrawContext* draw_context) {
    sead::GraphicsContext context;
    context.setDepthTestEnable(false);
    context.setDepthWriteEnable(false);
    context.setBlendEnableMask(0);
    context.setColorMask(0xffffff);
    context.apply(draw_context);
}

bool LocalLightMapObj::updateSHDataId(s32 id) {
    if (mSHDataId == id)
        return false;

    mSHDataId = id;
    return true;
}

}  // namespace agl::lght
