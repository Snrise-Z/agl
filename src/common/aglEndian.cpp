#include "common/aglEndian.h"

#include <cstring>

#include <math/seadVector.h>

namespace agl {

namespace {

// Converts a single precision floating point value to the half precision encoding used by the
// texture formats the light map renderer writes. Values that cannot be represented are flushed to
// the closest half precision value.
inline u16 toHalfFloat(f32 value) {
    u32 bits;
    std::memcpy(&bits, &value, sizeof(bits));

    const u16 sign = static_cast<u16>((bits >> 16) & 0x8000);
    const u32 exponent = bits & 0x7f800000;
    if (exponent == 0x7f800000) {
        const u32 mantissa = bits & 0x7fffff;
        if (mantissa == 0)
            return static_cast<u16>(sign | 0x7c00);
        if (mantissa < 0x400000)
            return static_cast<u16>(sign | 0x7dff);
        return static_cast<u16>((bits >> 16) | 0x7fff);
    }

    const s32 halfExponent = static_cast<s32>(exponent >> 23) - 0x70;
    if (halfExponent >= 0x1f)
        return static_cast<u16>(sign | 0x7c00);
    if (exponent <= 0x38000000)
        return sign;

    return static_cast<u16>(((bits >> 13) & 0x3ff) | sign | ((halfExponent & 0x1f) << 10));
}

}  // namespace

// NON_MATCHING: the packed result is identical; the compiler hoists the shared exponent limit out
// of the four conversions and lowers the mantissa comparison differently, so the instruction
// selection and register allocation differ from the original.
u64 Endian::toTextureFloat16(const sead::Vector4<float>& value) {
    const u16 r0 = toHalfFloat(value.x);
    const u16 r1 = toHalfFloat(value.y);
    const u16 r2 = toHalfFloat(value.z);
    const u16 r3 = toHalfFloat(value.w);

    return (static_cast<u64>(r0) | (static_cast<u64>(r1) << 16)) |
           ((static_cast<u64>(r2) | (static_cast<u64>(r3) << 16)) << 32);
}

}  // namespace agl
