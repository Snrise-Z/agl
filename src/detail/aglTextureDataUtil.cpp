#include "detail/aglTextureDataUtil.h"

namespace agl::detail {

NVNformat TextureDataUtil::convFormatAGLToDriver(TextureFormat format) {
    static const NVNformat cFormatTable[static_cast<u32>(TextureFormat::cTextureFormat_Num)] = {
        NVN_FORMAT_NONE,               // cTextureFormat_Invalid
        NVN_FORMAT_R8,                 // cTextureFormat_R8_uNorm
        NVN_FORMAT_R8UI,               // cTextureFormat_R8_uInt
        NVN_FORMAT_R8SN,               // cTextureFormat_R8_sNorm
        NVN_FORMAT_R8I,                // cTextureFormat_R8_sInt
        NVN_FORMAT_R16,                // cTextureFormat_R16_uNorm
        NVN_FORMAT_R16UI,              // cTextureFormat_R16_uInt
        NVN_FORMAT_R16SN,              // cTextureFormat_R16_sNorm
        NVN_FORMAT_R16I,               // cTextureFormat_R16_sInt
        NVN_FORMAT_R16F,               // cTextureFormat_R16_float
        NVN_FORMAT_RG8,                // cTextureFormat_R8_G8_uNorm
        NVN_FORMAT_RG8UI,              // cTextureFormat_R8_G8_uInt
        NVN_FORMAT_RG8SN,              // cTextureFormat_R8_G8_sNorm
        NVN_FORMAT_RG8I,               // cTextureFormat_R8_G8_sInt
        NVN_FORMAT_RGB565,             // cTextureFormat_R5_G6_B5_uNorm
        NVN_FORMAT_A1BGR5,             // cTextureFormat_A1_B5_G5_R5_uNorm
        NVN_FORMAT_RGBA4,              // cTextureFormat_R4_G4_B4_A4_uNorm
        NVN_FORMAT_RGB5A1,             // cTextureFormat_R5_G5_B5_A1_uNorm
        NVN_FORMAT_R32UI,              // cTextureFormat_R32_uInt
        NVN_FORMAT_R32I,               // cTextureFormat_R32_sInt
        NVN_FORMAT_R32F,               // cTextureFormat_R32_float
        NVN_FORMAT_RG16,               // cTextureFormat_R16_G16_uNorm
        NVN_FORMAT_RG16UI,             // cTextureFormat_R16_G16_uInt
        NVN_FORMAT_RG16SN,             // cTextureFormat_R16_G16_sNorm
        NVN_FORMAT_RG16I,              // cTextureFormat_R16_G16_sInt
        NVN_FORMAT_RG16F,              // cTextureFormat_R16_G16_float
        NVN_FORMAT_R11G11B10F,         // cTextureFormat_R11_G11_B10_float
        NVN_FORMAT_RGB10A2,            // cTextureFormat_A2_B10_G10_R10_uNorm
        NVN_FORMAT_RGB10A2UI,          // cTextureFormat_A2_B10_G10_R10_uInt
        NVN_FORMAT_RGBA8,              // cTextureFormat_R8_G8_B8_A8_uNorm
        NVN_FORMAT_RGBA8UI,            // cTextureFormat_R8_G8_B8_A8_uInt
        NVN_FORMAT_RGBA8SN,            // cTextureFormat_R8_G8_B8_A8_sNorm
        NVN_FORMAT_RGBA8I,             // cTextureFormat_R8_G8_B8_A8_sInt
        NVN_FORMAT_RGBA8_SRGB,         // cTextureFormat_R8_G8_B8_A8_SRGB
        NVN_FORMAT_RGB10A2,            // cTextureFormat_R10_G10_B10_A2_uNorm
        NVN_FORMAT_RGB10A2UI,          // cTextureFormat_R10_G10_B10_A2_uInt
        NVN_FORMAT_RG32UI,             // cTextureFormat_R32_G32_uInt
        NVN_FORMAT_RG32I,              // cTextureFormat_R32_G32_sInt
        NVN_FORMAT_RG32F,              // cTextureFormat_R32_G32_float
        NVN_FORMAT_RGBA16,             // cTextureFormat_R16_G16_B16_A16_uNorm
        NVN_FORMAT_RGBA16UI,           // cTextureFormat_R16_G16_B16_A16_uInt
        NVN_FORMAT_RGBA16SN,           // cTextureFormat_R16_G16_B16_A16_sNorm
        NVN_FORMAT_RGBA16I,            // cTextureFormat_R16_G16_B16_A16_sInt
        NVN_FORMAT_RGBA16F,            // cTextureFormat_R16_G16_B16_A16_float
        NVN_FORMAT_RGBA32UI,           // cTextureFormat_R32_G32_B32_A32_uInt
        NVN_FORMAT_RGBA32I,            // cTextureFormat_R32_G32_B32_A32_sInt
        NVN_FORMAT_RGBA32F,            // cTextureFormat_R32_G32_B32_A32_float
        NVN_FORMAT_RGBA_DXT1,          // cTextureFormat_BC1_uNorm
        NVN_FORMAT_RGBA_DXT1_SRGB,     // cTextureFormat_BC1_SRGB
        NVN_FORMAT_RGBA_DXT3,          // cTextureFormat_BC2_uNorm
        NVN_FORMAT_RGBA_DXT3_SRGB,     // cTextureFormat_BC2_SRGB
        NVN_FORMAT_RGBA_DXT5,          // cTextureFormat_BC3_uNorm
        NVN_FORMAT_RGBA_DXT5_SRGB,     // cTextureFormat_BC3_SRGB
        NVN_FORMAT_RGTC1_UNORM,        // cTextureFormat_BC4_uNorm
        NVN_FORMAT_RGTC1_SNORM,        // cTextureFormat_BC4_sNorm
        NVN_FORMAT_RGTC2_UNORM,        // cTextureFormat_BC5_uNorm
        NVN_FORMAT_RGTC2_SNORM,        // cTextureFormat_BC5_sNorm
        NVN_FORMAT_BPTC_UNORM,         // cTextureFormat_BC7_uNorm
        NVN_FORMAT_BPTC_UNORM_SRGB,    // cTextureFormat_BC7_SRGB
        NVN_FORMAT_DEPTH16,            // cTextureFormat_Depth_16
        NVN_FORMAT_DEPTH32F,           // cTextureFormat_Depth_32
        NVN_FORMAT_DEPTH24_STENCIL8,   // cTextureFormat_Depth_24_uNorm_Stencil_8
        NVN_FORMAT_DEPTH32F_STENCIL8,  // cTextureFormat_Depth_32_float_Stencil_8
    };
    return cFormatTable[static_cast<u32>(format)];
}

TextureFormat TextureDataUtil::convFormatNNGfxToAGL(nn::gfx::ImageFormat format) {
    switch (format) {
    case nn::gfx::ImageFormat_R8_Unorm:
        return TextureFormat::cTextureFormat_R8_uNorm;
    case nn::gfx::ImageFormat_R8_Snorm:
        return TextureFormat::cTextureFormat_R8_sNorm;
    case nn::gfx::ImageFormat_R8_Uint:
        return TextureFormat::cTextureFormat_R8_uInt;
    case nn::gfx::ImageFormat_R8_Sint:
        return TextureFormat::cTextureFormat_R8_sInt;
    case nn::gfx::ImageFormat_R4_G4_B4_A4_Unorm:
        return TextureFormat::cTextureFormat_R4_G4_B4_A4_uNorm;
    case nn::gfx::ImageFormat_R5_G5_B5_A1_Unorm:
        return TextureFormat::cTextureFormat_R5_G5_B5_A1_uNorm;
    case nn::gfx::ImageFormat_A1_B5_G5_R5_Unorm:
        return TextureFormat::cTextureFormat_A1_B5_G5_R5_uNorm;
    case nn::gfx::ImageFormat_R5_G6_B5_Unorm:
        return TextureFormat::cTextureFormat_R5_G6_B5_uNorm;
    case nn::gfx::ImageFormat_R16_Unorm:
        return TextureFormat::cTextureFormat_R16_uNorm;
    case nn::gfx::ImageFormat_R16_Snorm:
        return TextureFormat::cTextureFormat_R16_sNorm;
    case nn::gfx::ImageFormat_R16_Uint:
        return TextureFormat::cTextureFormat_R16_uInt;
    case nn::gfx::ImageFormat_R16_Sint:
        return TextureFormat::cTextureFormat_R16_sInt;
    case nn::gfx::ImageFormat_R16_Float:
        return TextureFormat::cTextureFormat_R16_float;
    case nn::gfx::ImageFormat_D16_Unorm:
        return TextureFormat::cTextureFormat_Depth_16;
    case nn::gfx::ImageFormat_R8_G8_Unorm:
        return TextureFormat::cTextureFormat_R8_G8_uNorm;
    case nn::gfx::ImageFormat_R8_G8_Snorm:
        return TextureFormat::cTextureFormat_R8_G8_sNorm;
    case nn::gfx::ImageFormat_R8_G8_Uint:
        return TextureFormat::cTextureFormat_R8_G8_uInt;
    case nn::gfx::ImageFormat_R8_G8_Sint:
        return TextureFormat::cTextureFormat_R8_G8_sInt;
    case nn::gfx::ImageFormat_R8_G8_B8_A8_Unorm:
        return TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
    case nn::gfx::ImageFormat_R8_G8_B8_A8_Snorm:
        return TextureFormat::cTextureFormat_R8_G8_B8_A8_sNorm;
    case nn::gfx::ImageFormat_R8_G8_B8_A8_Uint:
        return TextureFormat::cTextureFormat_R8_G8_B8_A8_uInt;
    case nn::gfx::ImageFormat_R8_G8_B8_A8_Sint:
        return TextureFormat::cTextureFormat_R8_G8_B8_A8_sInt;
    case nn::gfx::ImageFormat_R8_G8_B8_A8_UnormSrgb:
        return TextureFormat::cTextureFormat_R8_G8_B8_A8_SRGB;
    case nn::gfx::ImageFormat_R10_G10_B10_A2_Unorm:
        return TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm;
    case nn::gfx::ImageFormat_R10_G10_B10_A2_Uint:
        return TextureFormat::cTextureFormat_R10_G10_B10_A2_uInt;
    case nn::gfx::ImageFormat_R11_G11_B10_Float:
        return TextureFormat::cTextureFormat_R11_G11_B10_float;
    case nn::gfx::ImageFormat_R16_G16_Unorm:
        return TextureFormat::cTextureFormat_R16_G16_uNorm;
    case nn::gfx::ImageFormat_R16_G16_Snorm:
        return TextureFormat::cTextureFormat_R16_G16_sNorm;
    case nn::gfx::ImageFormat_R16_G16_Uint:
        return TextureFormat::cTextureFormat_R16_G16_uInt;
    case nn::gfx::ImageFormat_R16_G16_Sint:
        return TextureFormat::cTextureFormat_R16_G16_sInt;
    case nn::gfx::ImageFormat_R16_G16_Float:
        return TextureFormat::cTextureFormat_R16_G16_float;
    case nn::gfx::ImageFormat_D24_Unorm_S8_Uint:
        return TextureFormat::cTextureFormat_Depth_24_uNorm_Stencil_8;
    case nn::gfx::ImageFormat_R32_Uint:
        return TextureFormat::cTextureFormat_R32_uInt;
    case nn::gfx::ImageFormat_R32_Sint:
        return TextureFormat::cTextureFormat_R32_sInt;
    case nn::gfx::ImageFormat_R32_Float:
        return TextureFormat::cTextureFormat_R32_float;
    case nn::gfx::ImageFormat_D32_Float:
        return TextureFormat::cTextureFormat_Depth_32;
    case nn::gfx::ImageFormat_R16_G16_B16_A16_Unorm:
        return TextureFormat::cTextureFormat_R16_G16_B16_A16_uNorm;
    case nn::gfx::ImageFormat_R16_G16_B16_A16_Snorm:
        return TextureFormat::cTextureFormat_R16_G16_B16_A16_sNorm;
    case nn::gfx::ImageFormat_R16_G16_B16_A16_Uint:
        return TextureFormat::cTextureFormat_R16_G16_B16_A16_uInt;
    case nn::gfx::ImageFormat_R16_G16_B16_A16_Sint:
        return TextureFormat::cTextureFormat_R16_G16_B16_A16_sInt;
    case nn::gfx::ImageFormat_R16_G16_B16_A16_Float:
        return TextureFormat::cTextureFormat_R16_G16_B16_A16_float;
    case nn::gfx::ImageFormat_D32_Float_S8_Uint_X24:
        return TextureFormat::cTextureFormat_Depth_32_float_Stencil_8;
    case nn::gfx::ImageFormat_R32_G32_Uint:
        return TextureFormat::cTextureFormat_R32_G32_uInt;
    case nn::gfx::ImageFormat_R32_G32_Sint:
        return TextureFormat::cTextureFormat_R32_G32_sInt;
    case nn::gfx::ImageFormat_R32_G32_Float:
        return TextureFormat::cTextureFormat_R32_G32_float;
    case nn::gfx::ImageFormat_R32_G32_B32_A32_Uint:
        return TextureFormat::cTextureFormat_R32_G32_B32_A32_uInt;
    case nn::gfx::ImageFormat_R32_G32_B32_A32_Sint:
        return TextureFormat::cTextureFormat_R32_G32_B32_A32_sInt;
    case nn::gfx::ImageFormat_R32_G32_B32_A32_Float:
        return TextureFormat::cTextureFormat_R32_G32_B32_A32_float;
    case nn::gfx::ImageFormat_Bc1_Unorm:
        return TextureFormat::cTextureFormat_BC1_uNorm;
    case nn::gfx::ImageFormat_Bc1_UnormSrgb:
        return TextureFormat::cTextureFormat_BC1_SRGB;
    case nn::gfx::ImageFormat_Bc2_Unorm:
        return TextureFormat::cTextureFormat_BC2_uNorm;
    case nn::gfx::ImageFormat_Bc2_UnormSrgb:
        return TextureFormat::cTextureFormat_BC2_SRGB;
    case nn::gfx::ImageFormat_Bc3_Unorm:
        return TextureFormat::cTextureFormat_BC3_uNorm;
    case nn::gfx::ImageFormat_Bc3_UnormSrgb:
        return TextureFormat::cTextureFormat_BC3_SRGB;
    case nn::gfx::ImageFormat_Bc4_Unorm:
        return TextureFormat::cTextureFormat_BC4_uNorm;
    case nn::gfx::ImageFormat_Bc4_Snorm:
        return TextureFormat::cTextureFormat_BC4_sNorm;
    case nn::gfx::ImageFormat_Bc5_Unorm:
        return TextureFormat::cTextureFormat_BC5_uNorm;
    case nn::gfx::ImageFormat_Bc5_Snorm:
        return TextureFormat::cTextureFormat_BC5_sNorm;
    case nn::gfx::ImageFormat_Bc7_Unorm:
        return TextureFormat::cTextureFormat_BC7_uNorm;
    case nn::gfx::ImageFormat_Bc7_UnormSrgb:
        return TextureFormat::cTextureFormat_BC7_SRGB;
    default:
        return TextureFormat::cTextureFormat_Invalid;
    }
}

}  // namespace agl::detail
