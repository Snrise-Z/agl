#pragma once

#include <basis/seadTypes.h>
#include "common/aglGPUCommon.hpp"

namespace sead {
class Heap;
}

namespace agl {

class TextureData;

template <typename T>
class GPUMemBlock;

/// Reads a GX2 texture file (the "GTX" files of the Wii U assets, which stay big-endian) into a
/// TextureData.
class TextureDataInitializerGTX {
public:
    static void initialize(TextureData* texture_data, void* data, u32 index,
                           GPUMemBlock<u8>** mem_block, sead::Heap* heap);

private:
    // One section of a texture file. A fixed 0x10-byte prefix is followed by the section type and
    // the size of the payload that starts at 0x20.
    struct SectionHeader {
        u32 _00;    // 0x00
        u32 _04;    // 0x04
        u32 _08;    // 0x08
        u32 _0c;    // 0x0c
        u32 mType;  // 0x10
        u32 mSize;  // 0x14
        u32 _18;    // 0x18
        u32 _1c;    // 0x1c
    };
    static_assert(sizeof(SectionHeader) == 0x20);

    // A texture file: the 0x20-byte file header (whose fields are not read here) followed by the
    // first of the file's sections.
    struct File {
        u8 _00[0x20];            // 0x00
        SectionHeader mSection;  // 0x20
    };
    static_assert(sizeof(File) == 0x40);

    // The leading fields of a GX2 surface description, which the texture info section stores.
    struct SurfaceDesc {
        u32 mDimension;    // 0x00, a GX2SurfaceDim
        u32 mWidth;        // 0x04
        u32 mHeight;       // 0x08
        u32 mDepth;        // 0x0c
        u32 mMipLevelNum;  // 0x10
        u32 mFormat;       // 0x14, a GX2SurfaceFormat
    };
    static_assert(sizeof(SurfaceDesc) == 0x18);

    enum class SectionType : u32 {
        cEnd = 0x1,
        cTextureInfo = 0xb,
        cTextureData = 0xc,
    };

    // GX2 surface dimensions, matching GX2SurfaceDim.
    enum class GX2SurfaceDim : u32 {
        c1D = 0,
        c2D = 1,
        c3D = 2,
        cCubeMap = 3,
        c1D_Array = 4,
        c2D_Array = 5,
    };

    // GX2 surface formats, matching GX2SurfaceFormat.
    enum class GX2SurfaceFormat : u32 {
        cInvalid = 0,
        cR8_uNorm = 0x1,
        cR8_G8_uNorm = 0x7,
        cR5_G6_B5_uNorm = 0x8,
        cR5_G5_B5_A1_uNorm = 0xa,
        cR4_G4_B4_A4_uNorm = 0xb,
        cD24_uNorm_S8_uInt = 0x11,
        cR10_G10_B10_A2_uNorm = 0x19,
        cR8_uInt = 0x101,
        cR16_uInt = 0x105,
        cR8_G8_uInt = 0x107,
        cR32_uInt = 0x10d,
        cR16_G16_uInt = 0x10f,
        cR10_G10_B10_A2_uInt = 0x119,
        cR8_G8_B8_A8_uInt = 0x11a,
        cR32_G32_uInt = 0x11d,
        cR16_G16_B16_A16_uInt = 0x11f,
        cR32_G32_B32_A32_uInt = 0x122,
        cR8_sNorm = 0x201,
        cR8_G8_sNorm = 0x207,
        cR8_G8_B8_A8_sNorm = 0x21a,
        cR8_sInt = 0x301,
        cR16_sInt = 0x305,
        cR8_G8_sInt = 0x307,
        cR32_sInt = 0x30d,
        cR16_G16_sInt = 0x30f,
        cR8_G8_B8_A8_sInt = 0x31a,
        cR32_G32_sInt = 0x31d,
        cR16_G16_B16_A16_sInt = 0x31f,
        cR32_G32_B32_A32_sInt = 0x322,
        cR8_G8_B8_A8_SRGB = 0x41a,
        cR16_float = 0x806,
        cR32_float = 0x80e,
        cR16_G16_float = 0x810,
        cR11_G11_B10_float = 0x816,
        cD32_float_S8_uInt = 0x81c,
        cR32_G32_float = 0x81e,
        cR16_G16_B16_A16_float = 0x820,
        cR32_G32_B32_A32_float = 0x823,
    };
};

}  // namespace agl
