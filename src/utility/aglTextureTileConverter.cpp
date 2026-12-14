#include "utility/aglTextureTileConverter.h"

#include <math/seadMathCalcCommon.h>

#include "common/aglTextureFormatInfo.h"
#include "detail/aglSurface.h"

namespace agl {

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

}  // namespace agl
