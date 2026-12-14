#pragma once

#include <basis/seadTypes.h>

namespace agl::detail {

// Sampler state used to build an NVN sampler. The filter fields are stored separately from the
// NVN enumeration so that texture code can adjust the mipmap mode independently.
class SamplerObject {
public:
    SamplerObject();

    f32 mBorderColor[4];  // 0x00
    f32 mLodClampMin;     // 0x10
    f32 mLodClampMax;     // 0x14
    f32 mLodBias;         // 0x18
    u8 mMagFilter;        // 0x1c
    u8 mMinFilter;        // 0x1d
    u8 mMipFilter;        // 0x1e
    u8 mWrapModeS;        // 0x1f
    u8 mWrapModeT;        // 0x20
    u8 mWrapModeR;        // 0x21
    u8 mMaxAnisotropy;    // 0x22
    u8 mCompareFunc;      // 0x23
};
static_assert(sizeof(SamplerObject) == 0x24);

}  // namespace agl::detail
