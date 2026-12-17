#pragma once

#include <basis/seadTypes.h>
#include "common/aglGPUMemAddr.h"

namespace sead {
class Heap;
}

namespace agl {

class TextureData;

namespace detail {

// Fills in the SMAA area and search textures that FilterAA samples from.
class SMAAResTextureGenerator {
public:
    static u32 getAreaTextureImageByteSize();
    static void setupAreaTexture(TextureData& texture, GPUMemVoidAddr addr, u64 size,
                                 sead::Heap* heap);
    static s32 calcSearchPixel(s32 x, s32 y, bool flip);
    static u32 getSearchTextureImageByteSize();
    static void setupSearchTexture(TextureData& texture, GPUMemVoidAddr addr, u64 size,
                                   sead::Heap* heap);
};

}  // namespace detail
}  // namespace agl
