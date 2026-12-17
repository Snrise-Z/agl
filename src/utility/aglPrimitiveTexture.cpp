#include "utility/aglPrimitiveTexture.h"

#include <cstring>

#include <math/seadMathCalcCommon.h>
#include <prim/seadEndian.h>
#include <time/seadTickSpan.h>

#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglTextureData.h"
#include "driver/aglNVNMgr.h"

namespace agl::utl {

namespace {

const char* const cTextureName[PrimitiveTexture::cTextureNum] = {
    "Black1D",    "Black1DArray",   "Black2D",     "Black2DArray",   "Black3D",
    "BlackCube",  "BlackCubeArray", "White2D",     "WhiteCubeArray", "Zero2D",
    "Zero1D",     "Zero1DArray",    "Zero2DArray", "Zero3D",         "Red2D",
    "Green2D",    "Blue2D",         "Gray2D",      "DarkRed2D",      "DarkGreen2D",
    "DarkBlue2D", "Depth32_0",      "Depth32_1",   "DepthShadow",    "DepthShadowArray",
    "MipLevel",
};

// The mip level debug texture is filled with a horizontal gradient of these colours.
const u32 cMipLevelColor[16] = {
    0xff0000ff, 0xff00ff,   0xffff,     0xffff00ff, 0xff00ffff, 0xffffff, 0x7f0000ff, 0x7f00ff,
    0x7fff,     0x7f7f00ff, 0x7f007fff, 0x7f7fff,   0x3f0000ff, 0x3f00ff, 0x3fff,     0xff,
};

}  // namespace

PrimitiveTexture::PrimitiveTexture() {
    memset(mTextureSamplers, 0, sizeof(mTextureSamplers));
}

SEAD_SINGLETON_DISPOSER_IMPL(PrimitiveTexture)

// NON_MATCHING: the GPU memory block address is copied in a different member order before it is
// released; the released memory, the destroyed objects and the cleared slots are the same.
// Kept out of line so that the deleting destructor is a thunk that calls the complete object
// destructor, as in the original binary.
__attribute__((noinline)) PrimitiveTexture::~PrimitiveTexture() {
    for (s32 i = 0; i < cTextureNum; ++i) {
        mTextureSamplers[i]->deleteGPUMemBlock();
        delete mTextureSamplers[i];
        mTextureSamplers[i] = nullptr;
    }
}

// NON_MATCHING: only register allocation, instruction scheduling and the order of the switch case
// blocks differ; every texture is initialised, filled and sampled with the same values.
void PrimitiveTexture::initialize(sead::Heap* heap) {
    mDebugTexturePage.setUp(1, "agl::utl::PrimitiveTexture", heap);

    TextureData texture_data;

    for (s32 i = 0; i < cTextureNum; ++i) {
        texture_data.setDebugLabel(cTextureName[i]);

        TextureFormat format = TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
        u32 color = 0;
        switch (i) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
            color = sead::Endian::swapU32(0xff);
            break;
        case 7:
        case 8:
            color = sead::Endian::swapU32(0xffffffff);
            break;
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
            color = sead::Endian::swapU32(0);
            break;
        case 14:
            color = sead::Endian::swapU32(0xff0000ff);
            break;
        case 15:
            color = sead::Endian::swapU32(0xff00ff);
            break;
        case 16:
            color = sead::Endian::swapU32(0xffff);
            break;
        case 17:
            color = sead::Endian::swapU32(0x808080ff);
            break;
        case 18:
            color = sead::Endian::swapU32(0x8b0000ff);
            break;
        case 19:
            color = sead::Endian::swapU32(0x6400ff);
            break;
        case 20:
            color = sead::Endian::swapU32(0x8bff);
            break;
        case 21:
            format = TextureFormat::cTextureFormat_R32_float;
            break;
        case 22:
        case 23:
        case 24:
            format = TextureFormat::cTextureFormat_R32_float;
            color = 0x3f800000;
            break;
        case 25:
            format = TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
            break;
        }

        switch (i) {
        case 0:
        case 10:
            texture_data.initialize_(TextureType::cTextureType_1D, format, 4, 1, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        case 1:
        case 11:
            texture_data.initialize_(TextureType::cTextureType_CubeMap, format, 4, 1, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        case 3:
        case 12:
        case 24:
            texture_data.initialize_(TextureType::cTextureType_1D_Array, format, 4, 4, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        case 4:
        case 13:
            texture_data.initialize_(TextureType::cTextureType_3D, format, 4, 4, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        case 5:
            texture_data.initialize_(TextureType::cTextureType_CubeMap_Array, format, 4, 4, 6, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        case 6:
        case 8:
            texture_data.initializeCubeMapArray(format, 4, 4, 1, 1, TextureAttribute());
            break;
        case 9:
            texture_data.initialize_(TextureType::cTextureType_2D, format, 4, 4, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        case 25:
            texture_data.initialize_(TextureType::cTextureType_2D,
                                     TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, 16, 8, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        default:
            texture_data.initialize_(TextureType::cTextureType_2D, format, 4, 4, 1, 1,
                                     TextureAttribute(), MultiSampleType(), true);
            break;
        }

        const u32 storage_size = texture_data.mSurface.mStorageSize;
        GPUMemBlock<u8>* texture_block = new (heap, 8) GPUMemBlock<u8>();
        texture_block->allocBuffer_(storage_size, heap, texture_data.mSurface.mAlignment,
                                    MemoryAttribute::GpuCached);
        GPUMemAddrBase address(*texture_block, 0);

        u32* buffer = reinterpret_cast<u32*>(address.getAlignmentAddress());
        if (i == 25) {
            const u32 width = sead::Mathu::max(static_cast<u32>(texture_data.mSurface.mWidth), 1u);
            const s32 height = sead::Mathi::max(texture_data.getMinHeight_(),
                                                static_cast<s32>(texture_data.mSurface.mHeight));
            for (s32 y = 0; y < height; ++y)
                for (u32 x = 0; x < width; ++x)
                    buffer[y * width + x] = sead::Endian::swapU32(cMipLevelColor[x]);
        } else {
            for (u32 j = 0; j < storage_size / 4; ++j)
                buffer[j] = color;
        }

        texture_data.setImagePtr(address.getVoidAddr(), 0);
        driver::NVNMgr::instance()->toTile(&texture_data);

        TextureSampler* sampler = new (heap, 8) TextureSampler(texture_data);
        mTextureSamplers[i] = sampler;

        // The shadow textures are sampled with a comparison sampler.
        if (i == 23 || i == 24) {
            sampler->mSamplerObject.mWrapModeS = 7;
            sampler->mSamplerObject.mWrapModeT = 7;
            sampler->mSamplerObject.mWrapModeR = 7;
            sampler->setDirtyFlag(2);
            sampler->markCompareDirty();
            sampler->setDirtyFlag(0x10);
            sampler->mSamplerObject.mCompareFunc = 8;
            sampler->markCompareDirty();
            sampler->setDirtyFlag(0x10);
        }

        sampler->update();
    }
}

// Intentionally empty; the debug page is registered by its owner when debug tools are enabled.
void PrimitiveTexture::entryDebugPage() {}

}  // namespace agl::utl
