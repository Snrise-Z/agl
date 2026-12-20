#include "common/aglEndian.h"

#include <math/seadVector.h>

#include "detail/aglHalfFloat.h"

namespace agl {

// NON_MATCHING: the packed result is identical; the compiler hoists the shared exponent limit out
// of the four conversions and lowers the mantissa comparison differently, so the instruction
// selection and register allocation differ from the original.
u64 Endian::toTextureFloat16(const sead::Vector4<float>& value) {
    const u16 r0 = detail::toHalfFloat(value.x);
    const u16 r1 = detail::toHalfFloat(value.y);
    const u16 r2 = detail::toHalfFloat(value.z);
    const u16 r3 = detail::toHalfFloat(value.w);

    return (static_cast<u64>(r0) | (static_cast<u64>(r1) << 16)) |
           ((static_cast<u64>(r2) | (static_cast<u64>(r3) << 16)) << 32);
}

}  // namespace agl
