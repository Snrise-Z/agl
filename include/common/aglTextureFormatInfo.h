#pragma once

#include <basis/seadTypes.h>
#include "common/aglTextureEnum.h"

namespace agl {

class TextureFormatInfo {
public:
    static u32 getPixelByteSize(TextureFormat format);
    static u32 getComponentNum(TextureFormat format);
    static u32 getComponentBitSize(TextureFormat format, s32 component);
    static u32 getComponentOrder(TextureFormat format, s32 component);
    static bool isCompressed(TextureFormat format);
    static bool isRenderTargetCompressAvailable(TextureFormat format);
    static bool isNormalized(TextureFormat format);
    static bool isFloat(TextureFormat format);
    static bool isUnsigned(TextureFormat format);
    static bool isUsableAsRenderTargetDepth(TextureFormat format);
    static u8 getDefaultCompSel(TextureFormat format, s32 component);
};

}  // namespace agl
