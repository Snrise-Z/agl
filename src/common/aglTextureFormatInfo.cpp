#include "common/aglTextureFormatInfo.h"

namespace {

// Describes how one texture format is laid out: the bit width and channel index of each of its
// components (0xff marks a component the format does not have), the size in bytes of a single
// pixel and which properties the format has. The table is indexed by TextureFormat.
struct FormatInfo {
    u8 mCompBitSize[4];         // 0x00
    u8 mCompOrder[4];           // 0x04
    u8 mPixelByteSize;          // 0x08
    u8 mComponentNum;           // 0x09
    bool mIsCompressed;         // 0x0a
    bool mIsNormalized;         // 0x0b
    bool mIsFloat;              // 0x0c
    bool mIsUnsigned;           // 0x0d
    bool mIsRenderTargetColor;  // 0x0e
    bool mIsRenderTargetDepth;  // 0x0f
    bool mIsSRGB;               // 0x10
};
static_assert(sizeof(FormatInfo) == 0x11, "agl::FormatInfo size mismatch");

const FormatInfo cFormatInfo[] = {
    {{0, 0, 0, 0}, {0xff, 0xff, 0xff, 0xff}, 0, 0, false, false, false, false, false, false, false},
    {{8, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 1, 1, false, true, false, true, true, false, false},
    {{8, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 1, 1, false, false, false, true, true, false, false},
    {{8, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 1, 1, false, true, false, false, true, false, false},
    {{8, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 1, 1, false, false, false, false, true, false, false},
    {{16, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 2, 1, false, true, false, true, true, false, false},
    {{16, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 2, 1, false, false, false, true, true, false, false},
    {{16, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 2, 1, false, true, false, false, true, false, false},
    {{16, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 2, 1, false, false, false, false, true, false, false},
    {{16, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 2, 1, false, false, true, false, true, false, false},
    {{8, 8, 0, 0}, {1, 0, 0xff, 0xff}, 2, 2, false, true, false, true, true, false, false},
    {{8, 8, 0, 0}, {1, 0, 0xff, 0xff}, 2, 2, false, false, false, true, true, false, false},
    {{8, 8, 0, 0}, {1, 0, 0xff, 0xff}, 2, 2, false, true, false, false, true, false, false},
    {{8, 8, 0, 0}, {1, 0, 0xff, 0xff}, 2, 2, false, false, false, false, true, false, false},
    {{5, 6, 5, 0}, {2, 1, 0, 0xff}, 2, 3, false, true, false, true, false, false, false},
    {{5, 5, 5, 1}, {0, 1, 2, 3}, 2, 4, false, true, false, true, false, false, false},
    {{4, 4, 4, 4}, {3, 2, 1, 0}, 2, 4, false, true, false, true, false, false, false},
    {{5, 5, 5, 1}, {3, 2, 1, 0}, 2, 4, false, true, false, true, false, false, false},
    {{32, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 4, 1, false, false, false, true, true, false, false},
    {{32, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 4, 1, false, false, false, false, true, false, false},
    {{32, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 4, 1, false, false, true, false, true, false, false},
    {{16, 16, 0, 0}, {1, 0, 0xff, 0xff}, 4, 2, false, true, false, true, true, false, false},
    {{16, 16, 0, 0}, {1, 0, 0xff, 0xff}, 4, 2, false, false, false, true, true, false, false},
    {{16, 16, 0, 0}, {1, 0, 0xff, 0xff}, 4, 2, false, true, false, false, true, false, false},
    {{16, 16, 0, 0}, {1, 0, 0xff, 0xff}, 4, 2, false, false, false, false, true, false, false},
    {{16, 16, 0, 0}, {1, 0, 0xff, 0xff}, 4, 2, false, false, true, false, true, false, false},
    {{11, 11, 10, 0}, {2, 1, 0, 0xff}, 4, 3, false, false, true, true, true, false, false},
    {{10, 10, 10, 2}, {0, 1, 2, 3}, 4, 4, false, true, false, true, true, false, false},
    {{10, 10, 10, 2}, {0, 1, 2, 3}, 4, 4, false, false, false, true, true, false, false},
    {{8, 8, 8, 8}, {3, 2, 1, 0}, 4, 4, false, true, false, true, true, false, false},
    {{8, 8, 8, 8}, {3, 2, 1, 0}, 4, 4, false, false, false, true, true, false, false},
    {{8, 8, 8, 8}, {3, 2, 1, 0}, 4, 4, false, true, false, false, true, false, false},
    {{8, 8, 8, 8}, {3, 2, 1, 0}, 4, 4, false, false, false, false, true, false, false},
    {{8, 8, 8, 8}, {3, 2, 1, 0}, 4, 4, false, true, false, true, true, false, true},
    {{10, 10, 10, 2}, {3, 2, 1, 0}, 4, 4, false, true, false, true, true, false, false},
    {{10, 10, 10, 2}, {3, 2, 1, 0}, 4, 4, false, false, false, true, true, false, false},
    {{32, 32, 0, 0}, {0, 1, 0xff, 0xff}, 8, 2, false, false, false, true, true, false, false},
    {{32, 32, 0, 0}, {0, 1, 0xff, 0xff}, 8, 2, false, false, false, false, true, false, false},
    {{32, 32, 0, 0}, {0, 1, 0xff, 0xff}, 8, 2, false, false, true, false, true, false, false},
    {{16, 16, 16, 16}, {1, 0, 3, 2}, 8, 4, false, true, false, true, true, false, false},
    {{16, 16, 16, 16}, {1, 0, 3, 2}, 8, 4, false, false, false, true, true, false, false},
    {{16, 16, 16, 16}, {1, 0, 3, 2}, 8, 4, false, true, false, false, true, false, false},
    {{16, 16, 16, 16}, {1, 0, 3, 2}, 8, 4, false, false, false, false, true, false, false},
    {{16, 16, 16, 16}, {1, 0, 3, 2}, 8, 4, false, false, true, false, true, false, false},
    {{32, 32, 32, 32}, {0, 1, 2, 3}, 16, 4, false, false, false, true, true, false, false},
    {{32, 32, 32, 32}, {0, 1, 2, 3}, 16, 4, false, false, false, false, true, false, false},
    {{32, 32, 32, 32}, {0, 1, 2, 3}, 16, 4, false, false, true, false, true, false, false},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 8, 4, true, true, false, true, false, false, false},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 8, 4, true, true, false, true, false, false, true},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 16, 4, true, true, false, true, false, false, false},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 16, 4, true, true, false, true, false, false, true},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 16, 4, true, true, false, true, false, false, false},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 16, 4, true, true, false, true, false, false, true},
    {{0, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 8, 1, true, true, false, true, false, false, false},
    {{0, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 8, 1, true, true, false, false, false, false, false},
    {{0, 0, 0, 0}, {1, 0, 0xff, 0xff}, 16, 2, true, true, false, true, false, false, false},
    {{0, 0, 0, 0}, {1, 0, 0xff, 0xff}, 16, 2, true, true, false, false, false, false, false},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 16, 4, true, true, false, true, false, false, false},
    {{0, 0, 0, 0}, {3, 2, 1, 0}, 16, 4, true, true, false, true, false, false, true},
    {{16, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 2, 1, false, true, false, true, false, true, false},
    {{32, 0, 0, 0}, {0, 0xff, 0xff, 0xff}, 4, 1, false, false, true, false, false, true, false},
    {{24, 8, 0, 0}, {0, 1, 0xff, 0xff}, 4, 2, false, true, false, true, false, true, false},
    {{32, 8, 0, 0}, {0, 1, 0xff, 0xff}, 8, 2, false, false, true, true, false, true, false},
};

// Default component selection of a format, indexed by component. See TextureCompSel for the
// encoding.
const u32 cDefaultCompSel[][4] = {
    {0, 0, 0, 0}, {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 0, 0, 1},
    {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 3, 0, 1}, {2, 3, 0, 1},
    {2, 3, 0, 1}, {2, 3, 0, 1}, {2, 3, 4, 1}, {5, 4, 3, 2}, {2, 3, 4, 5}, {2, 3, 4, 5},
    {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 0, 0, 1}, {2, 3, 0, 1}, {2, 3, 0, 1}, {2, 3, 0, 1},
    {2, 3, 0, 1}, {2, 3, 0, 1}, {2, 3, 4, 1}, {5, 4, 3, 2}, {5, 4, 3, 2}, {2, 3, 4, 5},
    {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5},
    {2, 3, 0, 1}, {2, 3, 0, 1}, {2, 3, 0, 1}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5},
    {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5},
    {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 0, 0, 1},
    {2, 0, 0, 1}, {2, 3, 0, 1}, {2, 3, 0, 1}, {2, 3, 4, 5}, {2, 3, 4, 5}, {2, 0, 0, 1},
    {2, 0, 0, 1}, {2, 2, 2, 1}, {2, 2, 2, 1},
};

// Bit sets indexed by TextureFormat of the formats with the corresponding property; the compiler
// folds the sets into this form when a format list is tested without indexing the table above.
constexpr u64 cNormalizedFormats = 0x2fff8286a8a3d4aa;
constexpr u64 cFloatFormats = 0x5000484006100200;
constexpr u64 cUnsignedFormats = 0x6ebf919e7c67cc66;

}  // namespace

namespace agl {

u32 TextureFormatInfo::getPixelByteSize(TextureFormat format) {
    return cFormatInfo[static_cast<u32>(format)].mPixelByteSize;
}

u32 TextureFormatInfo::getComponentNum(TextureFormat format) {
    return cFormatInfo[static_cast<u32>(format)].mComponentNum;
}

u32 TextureFormatInfo::getComponentBitSize(TextureFormat format, s32 component) {
    return cFormatInfo[static_cast<u32>(format)].mCompBitSize[component];
}

u32 TextureFormatInfo::getComponentOrder(TextureFormat format, s32 component) {
    return cFormatInfo[static_cast<u32>(format)].mCompOrder[component];
}

bool TextureFormatInfo::isCompressed(TextureFormat format) {
    const u64 value = static_cast<u32>(format);
    return value - static_cast<u32>(TextureFormat::cTextureFormat_BC1_uNorm) <
           static_cast<u32>(TextureFormat::cTextureFormat_Depth_16) -
               static_cast<u32>(TextureFormat::cTextureFormat_BC1_uNorm);
}

bool TextureFormatInfo::isNormalized(TextureFormat format) {
    return (cNormalizedFormats >> static_cast<u32>(format)) & 1;
}

// NON_MATCHING: identical logic; only the order in which the two range checks are scheduled and
// the registers they are assigned to differ.
bool TextureFormatInfo::isRenderTargetCompressAvailable(TextureFormat format) {
    const u32 value = static_cast<u32>(format);
    // Available unless the format is block compressed or one of the small R8/R16 formats.
    return value - static_cast<u32>(TextureFormat::cTextureFormat_BC1_uNorm) >
               static_cast<u32>(TextureFormat::cTextureFormat_BC7_SRGB) -
                   static_cast<u32>(TextureFormat::cTextureFormat_BC1_uNorm) &&
           value - static_cast<u32>(TextureFormat::cTextureFormat_R8_uNorm) >
               static_cast<u32>(TextureFormat::cTextureFormat_R5_G5_B5_A1_uNorm) -
                   static_cast<u32>(TextureFormat::cTextureFormat_R8_uNorm);
}

bool TextureFormatInfo::isFloat(TextureFormat format) {
    return (cFloatFormats >> static_cast<u32>(format)) & 1;
}

bool TextureFormatInfo::isUnsigned(TextureFormat format) {
    return (cUnsignedFormats >> static_cast<u32>(format)) & 1;
}

bool TextureFormatInfo::isUsableAsRenderTargetDepth(TextureFormat format) {
    const u64 value = static_cast<u32>(format);
    return value - static_cast<u32>(TextureFormat::cTextureFormat_Depth_16) <
           static_cast<u32>(TextureFormat::cTextureFormat_Num) -
               static_cast<u32>(TextureFormat::cTextureFormat_Depth_16);
}

u8 TextureFormatInfo::getDefaultCompSel(TextureFormat format, s32 component) {
    return static_cast<u8>(cDefaultCompSel[static_cast<u32>(format)][component]);
}

}  // namespace agl
