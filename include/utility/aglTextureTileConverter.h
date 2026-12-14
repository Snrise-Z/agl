#pragma once

#include <basis/seadTypes.h>
#include "common/aglTextureEnum.h"

namespace agl {

// Computes the storage size of a texture for the layout requested by Mode.
class TextureTileConverter {
public:
    enum Mode {
        cMode_Linear = 0,        // size of the linear layout, computed directly
        cMode_LinearStride = 1,  // size of the linear layout, computed by the driver
        cMode_Tiled = 2,         // size of the tiled layout, computed by the driver
    };

    static u32 calcByteSize(TextureType type, TextureFormat format, s32 width, s32 height,
                            s32 depth, s32 mipLevelNum, Mode mode);
};

}  // namespace agl
