#pragma once

#include <basis/seadTypes.h>
#include "common/aglGPUCommon.hpp"
#include "common/aglTextureEnum.h"

namespace sead {
class Heap;
}

namespace agl {

class TextureData;

class TextureDataInitializerRAW {
public:
    static void initialize(TextureData* texture_data, GPUMemVoidAddr addr, u64 size,
                           TextureFormat format, s32 width, s32 height, sead::Heap* heap);
    static void copyTileImage(TextureData* texture_data, ConstGPUMemVoidAddr addr, u32 size);
};

}  // namespace agl
