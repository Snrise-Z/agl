#pragma once

#include <basis/seadTypes.h>
#include "common/aglTextureEnum.h"

namespace agl::utl {

// Result of MultiFilter::calcResultInfo. The format is proposed by the active filter units and the
// size fields are clamped by the chain as they are processed.
class MultiFilterResultInfo {
public:
    agl::TextureFormat mFormat;  // 0x0
    s32 mWidth;                  // 0x4
    s32 mHeight;                 // 0x8
    s32 mMaxWidth;               // 0xc
    s32 mMaxHeight;              // 0x10
};

}  // namespace agl::utl
