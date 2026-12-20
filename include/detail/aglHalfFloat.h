#pragma once

#include <cstring>
#include <basis/seadTypes.h>

namespace agl::detail {

// Converts a single precision floating point value to the half precision encoding used by the
// texture formats the light pre-pass and the light map renderer write. Values that cannot be
// represented are flushed to the closest half precision value; a NaN keeps its sign and the upper
// bits of its payload.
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

}  // namespace agl::detail
