#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>

namespace agl::driver {

/// An NVN sampler with room for the whole object. The nvn header under-declares NVNsampler as
/// 0x30 bytes even though the real object is 0x60 bytes long, so the extra space is reserved here
/// for samplers that agl builds and owns itself.
struct alignas(8) NVNsamplerObject {
    NVNsampler mSampler;  // 0x00
    u8 _30[0x30];         // 0x30
};
static_assert(sizeof(NVNsamplerObject) == 0x60);

}  // namespace agl::driver
