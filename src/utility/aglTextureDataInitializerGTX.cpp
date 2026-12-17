#include "utility/aglTextureDataInitializerGTX.h"

#include <cstring>

#include <math/seadMathCalcCommon.h>
#include <prim/seadEndian.h>

#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglTextureData.h"
#include "driver/aglNVNMgr.h"

namespace agl {

// NON_MATCHING: the logic is identical; the compiler keeps the texture index, the section counters
// and the converted format in different registers, spills and reloads the incoming arguments at
// different points, and lays the format switch blocks out in a different order.
void TextureDataInitializerGTX::initialize(TextureData* texture_data, void* data, u32 index,
                                           GPUMemBlock<u8>** mem_block, sead::Heap* heap) {
    const File* file = static_cast<const File*>(data);
    const SectionHeader* section = &file->mSection;
    u32 info_index = 0;
    u32 data_index = 0;

    for (;;) {
        const SectionType type = static_cast<SectionType>(sead::Endian::swapU32(section->mType));
        const u32 size = sead::Endian::swapU32(section->mSize);
        const u8* payload = reinterpret_cast<const u8*>(section + 1);

        switch (type) {
        case SectionType::cTextureInfo: {
            if (info_index++ != index)
                break;

            const SurfaceDesc* surface = reinterpret_cast<const SurfaceDesc*>(payload);

            TextureFormat format;
            switch (static_cast<GX2SurfaceFormat>(sead::Endian::swapU32(surface->mFormat))) {
            case GX2SurfaceFormat::cR8_uNorm:
                format = TextureFormat::cTextureFormat_R8_uNorm;
                break;
            case GX2SurfaceFormat::cR8_G8_uNorm:
                format = TextureFormat::cTextureFormat_R8_G8_uNorm;
                break;
            case GX2SurfaceFormat::cR5_G6_B5_uNorm:
                format = TextureFormat::cTextureFormat_R5_G6_B5_uNorm;
                break;
            case GX2SurfaceFormat::cR5_G5_B5_A1_uNorm:
                format = TextureFormat::cTextureFormat_R5_G5_B5_A1_uNorm;
                break;
            case GX2SurfaceFormat::cR4_G4_B4_A4_uNorm:
                format = TextureFormat::cTextureFormat_R4_G4_B4_A4_uNorm;
                break;
            case GX2SurfaceFormat::cD24_uNorm_S8_uInt:
                format = TextureFormat::cTextureFormat_Depth_24_uNorm_Stencil_8;
                break;
            case GX2SurfaceFormat::cR10_G10_B10_A2_uNorm:
                format = TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm;
                break;
            case GX2SurfaceFormat::cR8_uInt:
                format = TextureFormat::cTextureFormat_R8_uInt;
                break;
            case GX2SurfaceFormat::cR16_uInt:
                format = TextureFormat::cTextureFormat_R16_uInt;
                break;
            case GX2SurfaceFormat::cR8_G8_uInt:
                format = TextureFormat::cTextureFormat_R8_G8_uInt;
                break;
            case GX2SurfaceFormat::cR32_uInt:
                format = TextureFormat::cTextureFormat_R32_uInt;
                break;
            case GX2SurfaceFormat::cR16_G16_uInt:
                format = TextureFormat::cTextureFormat_R16_G16_uInt;
                break;
            case GX2SurfaceFormat::cR10_G10_B10_A2_uInt:
                format = TextureFormat::cTextureFormat_R10_G10_B10_A2_uInt;
                break;
            case GX2SurfaceFormat::cR8_G8_B8_A8_uInt:
                format = TextureFormat::cTextureFormat_R8_G8_B8_A8_uInt;
                break;
            case GX2SurfaceFormat::cR32_G32_uInt:
                format = TextureFormat::cTextureFormat_R32_G32_uInt;
                break;
            case GX2SurfaceFormat::cR16_G16_B16_A16_uInt:
                format = TextureFormat::cTextureFormat_R16_G16_B16_A16_uInt;
                break;
            case GX2SurfaceFormat::cR32_G32_B32_A32_uInt:
                format = TextureFormat::cTextureFormat_R32_G32_B32_A32_uInt;
                break;
            case GX2SurfaceFormat::cR8_sNorm:
                format = TextureFormat::cTextureFormat_R8_sNorm;
                break;
            case GX2SurfaceFormat::cR8_G8_sNorm:
                format = TextureFormat::cTextureFormat_R8_G8_sNorm;
                break;
            case GX2SurfaceFormat::cR8_G8_B8_A8_sNorm:
                format = TextureFormat::cTextureFormat_R8_G8_B8_A8_sNorm;
                break;
            case GX2SurfaceFormat::cR8_sInt:
                format = TextureFormat::cTextureFormat_R8_sInt;
                break;
            case GX2SurfaceFormat::cR16_sInt:
                format = TextureFormat::cTextureFormat_R16_sInt;
                break;
            case GX2SurfaceFormat::cR8_G8_sInt:
                format = TextureFormat::cTextureFormat_R8_G8_sInt;
                break;
            case GX2SurfaceFormat::cR32_sInt:
                format = TextureFormat::cTextureFormat_R32_sInt;
                break;
            case GX2SurfaceFormat::cR16_G16_sInt:
                format = TextureFormat::cTextureFormat_R16_G16_sInt;
                break;
            case GX2SurfaceFormat::cR8_G8_B8_A8_sInt:
                format = TextureFormat::cTextureFormat_R8_G8_B8_A8_sInt;
                break;
            case GX2SurfaceFormat::cR32_G32_sInt:
                format = TextureFormat::cTextureFormat_R32_G32_sInt;
                break;
            case GX2SurfaceFormat::cR16_G16_B16_A16_sInt:
                format = TextureFormat::cTextureFormat_R16_G16_B16_A16_sInt;
                break;
            case GX2SurfaceFormat::cR32_G32_B32_A32_sInt:
                format = TextureFormat::cTextureFormat_R32_G32_B32_A32_sInt;
                break;
            case GX2SurfaceFormat::cR8_G8_B8_A8_SRGB:
                format = TextureFormat::cTextureFormat_R8_G8_B8_A8_SRGB;
                break;
            case GX2SurfaceFormat::cR16_float:
                format = TextureFormat::cTextureFormat_R16_float;
                break;
            case GX2SurfaceFormat::cR32_float:
                format = TextureFormat::cTextureFormat_R32_float;
                break;
            case GX2SurfaceFormat::cR16_G16_float:
                format = TextureFormat::cTextureFormat_R16_G16_float;
                break;
            case GX2SurfaceFormat::cR11_G11_B10_float:
                format = TextureFormat::cTextureFormat_R11_G11_B10_float;
                break;
            case GX2SurfaceFormat::cD32_float_S8_uInt:
                format = TextureFormat::cTextureFormat_Depth_32_float_Stencil_8;
                break;
            case GX2SurfaceFormat::cR32_G32_float:
                format = TextureFormat::cTextureFormat_R32_G32_float;
                break;
            case GX2SurfaceFormat::cR16_G16_B16_A16_float:
                format = TextureFormat::cTextureFormat_R16_G16_B16_A16_float;
                break;
            case GX2SurfaceFormat::cR32_G32_B32_A32_float:
                format = TextureFormat::cTextureFormat_R32_G32_B32_A32_float;
                break;
            default:
                // Formats the converter does not know are treated as a plain RGBA8 texture.
                format = TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
                break;
            }

            const u32 width = sead::Endian::swapU32(surface->mWidth);
            const u32 height = sead::Endian::swapU32(surface->mHeight);
            u32 depth = sead::Endian::swapU32(surface->mDepth);
            const u32 mip_level_num = sead::Endian::swapU32(surface->mMipLevelNum);
            TextureType texture_type;
            switch (static_cast<GX2SurfaceDim>(sead::Endian::swapU32(surface->mDimension))) {
            case GX2SurfaceDim::c3D:
                texture_type = TextureType::cTextureType_3D;
                break;
            case GX2SurfaceDim::cCubeMap:
                // A cube map is stored as a cube map array with a single six-face cube.
                texture_type = TextureType::cTextureType_CubeMap_Array;
                depth = 6;
                break;
            case GX2SurfaceDim::c2D_Array:
                texture_type = TextureType::cTextureType_1D_Array;
                break;
            default:
                texture_type = TextureType::cTextureType_2D;
                depth = 1;
                break;
            }

            texture_data->initialize_(texture_type, format, width, height, depth, mip_level_num,
                                      TextureAttribute(0), MultiSampleType(0), true);
            break;
        }
        case SectionType::cTextureData: {
            if (data_index++ != index)
                break;

            GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
            block->allocBuffer_(texture_data->mSurface.mStorageSize, heap,
                                texture_data->mSurface.mAlignment, MemoryAttribute::CpuCached);

            GPUMemAddrBase addr(*block, 0);
            const u32 copy_size =
                sead::Mathu::min(size, static_cast<u32>(texture_data->mSurface.mStorageSize));
            memcpy(block->getAlignmentAddress(), payload, copy_size);

            GPUMemAddrBase image_addr(*block, 0);
            texture_data->setImagePtr(image_addr.getVoidAddr(), 0);
            texture_data->flushCPUCache();

            if (mem_block != nullptr)
                *mem_block = block;
            break;
        }
        case SectionType::cEnd:
            texture_data->flushCPUCache();
            driver::NVNMgr::instance()->toTile(texture_data);
            return;
        default:
            break;
        }

        section = reinterpret_cast<const SectionHeader*>(payload + size);
    }
}

}  // namespace agl
