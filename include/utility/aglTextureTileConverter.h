#pragma once

#include <basis/seadTypes.h>
#include "common/aglGPUMemAddr.h"
#include "common/aglTextureEnum.h"

namespace agl {

// Converts the image of a texture between the memory layouts a Mode describes.
class TextureTileConverter {
public:
    enum Mode {
        cMode_Linear = 0,        // the image is packed row after row
        cMode_LinearStride = 1,  // every row starts at the pitch the driver requires
        cMode_Tiled = 2,         // the tiled layout the GPU reads
    };

    /// Storage size of the image of a texture with the layout requested by mode.
    static u32 calcByteSize(TextureType type, TextureFormat format, s32 width, s32 height,
                            s32 depth, s32 mipLevelNum, Mode mode);

    /// Copies the image of the texture described by the remaining arguments from src, which is
    /// laid out as srcMode, into dst, which is laid out as dstMode. dstByteSize is the byte size of
    /// the image at dst, and dstMip, dstMipByteSize and srcMip describe the mip chain the two image
    /// addresses sit in. One of the two modes has to be cMode_Tiled when the layouts differ.
    static void convert(const GPUMemAddrBase& dst, u32 dstByteSize, const GPUMemAddrBase& dstMip,
                        u32 dstMipByteSize, Mode dstMode, const GPUMemAddrBase& src,
                        const GPUMemAddrBase& srcMip, Mode srcMode, TextureType type,
                        TextureFormat format, s32 width, s32 height, s32 depth, s32 mipLevelNum);
};

}  // namespace agl
