#include "utility/aglTextureTileConverter.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>
#include <math/seadMathCalcCommon.h>

#include "common/aglTextureData.h"
#include "common/aglTextureFormatInfo.h"
#include "detail/aglSurface.h"

namespace agl {

namespace {

/// Texture description that a GPU texel transfer has to be given.
void initializeConvertTexture(TextureData* texture, TextureType type, TextureFormat format,
                              s32 width, s32 height, s32 depth, s32 mipLevelNum) {
    // The conversion copies the whole image, so no texture attribute is set.
    const TextureAttribute attribute = static_cast<TextureAttribute>(0);
    const MultiSampleType multi_sample_type = static_cast<MultiSampleType>(0);

    switch (type) {
    case TextureType::cTextureType_1D:
        texture->initialize_(type, format, width, 1, 1, mipLevelNum, attribute, multi_sample_type,
                             true);
        break;
    case TextureType::cTextureType_2D:
        texture->initialize_(type, format, width, height, 1, mipLevelNum, attribute,
                             multi_sample_type, true);
        break;
    case TextureType::cTextureType_3D:
        texture->initialize_(type, format, width, height, depth, mipLevelNum, attribute,
                             multi_sample_type, true);
        break;
    case TextureType::cTextureType_CubeMap:
        texture->initialize_(type, format, width, depth, 1, mipLevelNum, attribute,
                             multi_sample_type, true);
        break;
    case TextureType::cTextureType_1D_Array:
        texture->initialize_(type, format, width, height, depth, mipLevelNum, attribute,
                             multi_sample_type, true);
        break;
    case TextureType::cTextureType_CubeMap_Array:
        if (depth != 1)
            texture->initializeCubeMapArray(format, width, height, depth, mipLevelNum, attribute);
        else
            texture->initialize_(type, format, width, height, 6, mipLevelNum, attribute,
                                 multi_sample_type, true);
        break;
    default:
        break;
    }
}

}  // namespace

// NON_MATCHING: only instruction scheduling, register allocation and instruction selection differ
// (the final multiply-add is fused into a single instruction); the logic is the same.
u32 TextureTileConverter::calcByteSize(TextureType type, TextureFormat format, s32 width,
                                       s32 height, s32 depth, s32 mipLevelNum, Mode mode) {
    if (mode != cMode_Linear) {
        detail::Surface surface;
        surface.initialize(type, format, mipLevelNum,
                           static_cast<TextureAttribute>(mode == cMode_LinearStride),
                           MultiSampleType());
        surface.initializeSize(width, height, depth);
        surface.calcSizeAndAlignment();
        return surface.mStorageSize + surface.mMipSize;
    }

    const u32 pixelByteSize = TextureFormatInfo::getPixelByteSize(format) & 0xff;
    s32 size = 0;
    switch (type) {
    case TextureType::cTextureType_1D:
        size = pixelByteSize * width;
        break;
    case TextureType::cTextureType_2D:
        size = height * width * pixelByteSize;
        break;
    case TextureType::cTextureType_3D:
    case TextureType::cTextureType_1D_Array:
        size = height * width * depth * pixelByteSize;
        break;
    case TextureType::cTextureType_CubeMap:
        size = depth * width * pixelByteSize;
        break;
    case TextureType::cTextureType_CubeMap_Array:
        size = width * height * pixelByteSize * 6;
        break;
    default:
        break;
    }

    if (mipLevelNum < 2)
        return size;

    for (s32 level = 1; level < mipLevelNum; level++) {
        if (type == TextureType::cTextureType_1D) {
            width = sead::Mathi::max(width >> 1, 1);
            size += width * pixelByteSize;
            continue;
        }

        s32 mipSize;
        switch (type) {
        case TextureType::cTextureType_2D:
            width = sead::Mathi::max(width >> 1, 1);
            height = sead::Mathi::max(height >> 1, 1);
            depth = sead::Mathi::max(depth, 1);
            mipSize = height * pixelByteSize;
            break;
        case TextureType::cTextureType_3D:
            width = sead::Mathi::max(width >> 1, 1);
            height = sead::Mathi::max(height >> 1, 1);
            depth = sead::Mathi::max(depth >> 1, 1);
            mipSize = depth * pixelByteSize * height;
            break;
        case TextureType::cTextureType_CubeMap:
            width = sead::Mathi::max(width >> 1, 1);
            height = sead::Mathi::max(height, 1);
            depth = sead::Mathi::max(depth, 1);
            mipSize = depth * pixelByteSize;
            break;
        case TextureType::cTextureType_1D_Array:
            width = sead::Mathi::max(width >> 1, 1);
            height = sead::Mathi::max(height >> 1, 1);
            depth = sead::Mathi::max(depth, 1);
            mipSize = depth * pixelByteSize * height;
            break;
        case TextureType::cTextureType_CubeMap_Array:
            width = sead::Mathi::max(width >> 1, 1);
            height = sead::Mathi::max(height >> 1, 1);
            depth = sead::Mathi::max(depth, 1);
            mipSize = pixelByteSize * 6 * height;
            break;
        default:
            width = sead::Mathi::max(width, 1);
            height = sead::Mathi::max(height, 1);
            depth = sead::Mathi::max(depth, 1);
            mipSize = 0;
            break;
        }
        size += mipSize * width;
    }
    return size;
}

// NON_MATCHING: only stack slot assignment, register allocation and instruction scheduling
// differ. The address handed to setImagePtr for the tiled side gets one stack slot per call
// instead of the single slot both calls share, which makes the frame one slot larger and shifts
// every stack offset; the row copy loops keep their loop counter and their remaining row count in
// the other registers and increment the two pointers in the other order; and two of the
// initialize_ calls store their constant arguments in the other order. The code is the same size
// as the original.
void TextureTileConverter::convert(const GPUMemAddrBase& dst, u32 dstByteSize,
                                   const GPUMemAddrBase& dstMip, u32 dstMipByteSize, Mode dstMode,
                                   const GPUMemAddrBase& src, const GPUMemAddrBase& srcMip,
                                   Mode srcMode, TextureType type, TextureFormat format, s32 width,
                                   s32 height, s32 depth, s32 mipLevelNum) {
    // Only the two linear layouts can be converted by the CPU alone.
    if (dstMode == cMode_Linear || srcMode == cMode_Linear) {
        // The layout with a stride is the linear one the driver lays out, so it tells us the pitch
        // the padded rows of the image have to start at.
        TextureData texture_data;
        texture_data.initialize_(TextureType::cTextureType_2D, format, width, height, 1, 1,
                                 static_cast<TextureAttribute>(cMode_LinearStride),
                                 MultiSampleType(0), true);
        const u32 row_size = (TextureFormatInfo::getPixelByteSize(format) & 0xff) * width;
        const u32 row_pitch = texture_data.mSurface.mRowPitch;

        u8* dst_ptr = dst.getAlignmentAddress();
        u8* src_ptr = src.getAlignmentAddress();

        // The rows are only padded when the pitch is larger than their content.
        if (row_pitch == row_size) {
            memcpy(dst_ptr, src_ptr, dstByteSize);
            return;
        }

        if (dstMode == cMode_LinearStride && srcMode == cMode_Linear) {
            for (s32 y = 0; y < height; y++) {
                memcpy(dst_ptr, src_ptr, row_size);
                dst_ptr += row_pitch;
                src_ptr += row_size;
            }
        } else if (dstMode == cMode_Linear && srcMode == cMode_LinearStride) {
            for (s32 y = 0; y < height; y++) {
                memcpy(dst_ptr, src_ptr, row_size);
                dst_ptr += row_size;
                src_ptr += row_pitch;
            }
        }
        return;
    }

    // Two layouts that are both tiled or both strided hold the same bytes in the same order.
    if ((srcMode == cMode_Tiled) == (dstMode == cMode_Tiled)) {
        memcpy(dst.getAlignmentAddress(), src.getAlignmentAddress(), dstByteSize);
        return;
    }

    // The GPU copies the texels between the tiled image and the linear one.
    NVNcopyRegion region;
    region.xoffset = 0;
    region.yoffset = 0;
    region.zoffset = 0;
    region.width = width;
    region.height = height;
    region.depth = depth;

    TextureData texture_data;
    initializeConvertTexture(&texture_data, type, format, width, height, depth, mipLevelNum);

    // The NVN texture stands for the tiled side of the image, so the GPU converts between the two
    // layouts for us.
    if (srcMode == cMode_Tiled) {
        // The tiled source is read back into the linear destination.
        const GPUMemVoidAddr tiled_addr = src.getVoidAddr();
        texture_data.setImagePtr(tiled_addr, 0);
        const NVNtexture* nvn_texture = reinterpret_cast<const NVNtexture*>(&texture_data.mTexture);
        nvnTextureInvalidateTexels(nvn_texture, nullptr, &region);
        nvnTextureReadTexels(nvn_texture, nullptr, &region, dst.getAlignmentAddress());
    } else {
        // The tiled destination is filled from the linear source.
        const GPUMemVoidAddr tiled_addr = dst.getVoidAddr();
        texture_data.setImagePtr(tiled_addr, 0);
        const NVNtexture* nvn_texture = reinterpret_cast<const NVNtexture*>(&texture_data.mTexture);
        nvnTextureWriteTexels(nvn_texture, nullptr, &region, src.getAlignmentAddress());
        nvnTextureFlushTexels(nvn_texture, nullptr, &region);
    }
}

}  // namespace agl
