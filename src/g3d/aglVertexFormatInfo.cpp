#include "g3d/aglVertexFormatInfo.h"

#include <cstring>

#include <math/seadMathCalcCommon.h>
#include <math/seadVector.h>

namespace agl {

namespace {

// Converts a 16-bit half float to a single precision float.
inline f32 decodeHalf(u16 value) {
    u32 sign = static_cast<u32>(value & 0x8000) << 16;
    u32 exponent = value & 0x7c00;
    u32 mantissa = value & 0x3ff;

    u32 bits = sign;
    if (exponent != 0) {
        if (exponent == 0x7c00)
            exponent = 0x7f800000;
        else
            exponent = exponent * 0x2000 + 0x38000000;
        bits |= (mantissa << 13) | exponent;
    }

    f32 result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

// Reinterprets a 32-bit float pattern, flushing denormals to zero.
inline f32 decodeFloat(u32 value) {
    u32 sign = value & 0x80000000;
    u32 exponent = value & 0x7f800000;

    u32 bits = sign;
    if (exponent != 0) {
        if (exponent == 0x7f800000)
            bits = sign | 0x7f800000;
        else
            bits = value & 0xff800000;
        bits |= value & 0x7fffff;
    }

    f32 result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

// Sign-extends a field that was extracted from a packed value.
inline s32 signExtend(u32 value, u32 mask) {
    return static_cast<s32>((value & mask) | ((value & (mask + 1)) ? ~mask : 0));
}

}  // namespace

// NON_MATCHING: the logic is identical; the compiler merges the tails of several cases and lowers
// some conditional branches to conditional selects, so block order and the return sites differ.
void VertexFormatInfo::decodeVertexStreamValue(sead::Vector4<float>* dst, VertexStreamFormat format,
                                               const void* src) {
    dst->set(0.0f, 0.0f, 0.0f, 0.0f);

    switch (format) {
    case VertexStreamFormat::cVertexStreamFormat_R8_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_uInt:
        dst->x = static_cast<f32>(static_cast<const u8*>(src)[0]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R8_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_sInt:
        dst->x = static_cast<f32>(static_cast<const s8*>(src)[0]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_uInt:
        dst->x = static_cast<f32>(static_cast<const u16*>(src)[0]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R16_sInt:
        dst->x = static_cast<f32>(static_cast<const s16*>(src)[0]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R32_uInt:
        dst->x = static_cast<f32>(static_cast<const u32*>(src)[0]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R32_sInt:
        dst->x = static_cast<f32>(static_cast<const s32*>(src)[0]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R8_G8_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_uInt:
        dst->x = static_cast<f32>(static_cast<const u8*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u8*>(src)[1]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R8_G8_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_sInt:
        dst->x = static_cast<f32>(static_cast<const s8*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const s8*>(src)[1]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R16_G16_uInt:
        dst->x = static_cast<f32>(static_cast<const u16*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u16*>(src)[1]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R16_G16_sInt:
        dst->x = static_cast<f32>(static_cast<const s16*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const s16*>(src)[1]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_float:
        dst->x = decodeHalf(static_cast<const u16*>(src)[0]);
        dst->y = decodeHalf(static_cast<const u16*>(src)[1]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_float:
        dst->x = decodeFloat(static_cast<const u32*>(src)[0]);
        dst->y = decodeFloat(static_cast<const u32*>(src)[1]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_uInt:
        dst->x = static_cast<f32>(static_cast<const u32*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u32*>(src)[1]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_sInt:
        dst->x = static_cast<f32>(static_cast<const s32*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const s32*>(src)[1]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float:
        dst->x = decodeFloat(static_cast<const u32*>(src)[0]);
        dst->y = decodeFloat(static_cast<const u32*>(src)[1]);
        dst->z = decodeFloat(static_cast<const u32*>(src)[2]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_uInt:
    case VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_sInt:
        dst->x = static_cast<f32>(static_cast<const u32*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u32*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const u32*>(src)[2]);
        return;

    case VertexStreamFormat::cVertexStreamFormat_R8_G8_B8_A8_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_B8_A8_uInt:
        dst->x = static_cast<f32>(static_cast<const u8*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u8*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const u8*>(src)[2]);
        dst->w = static_cast<f32>(static_cast<const u8*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R8_G8_B8_A8_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_B8_A8_sInt:
        dst->x = static_cast<f32>(static_cast<const s8*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const s8*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const s8*>(src)[2]);
        dst->w = static_cast<f32>(static_cast<const s8*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_uInt:
        dst->x = static_cast<f32>(static_cast<const u16*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u16*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const u16*>(src)[2]);
        dst->w = static_cast<f32>(static_cast<const u16*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_sInt:
        dst->x = static_cast<f32>(static_cast<const s16*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const s16*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const s16*>(src)[2]);
        dst->w = static_cast<f32>(static_cast<const s16*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_float:
        dst->x = decodeHalf(static_cast<const u16*>(src)[0]);
        dst->y = decodeHalf(static_cast<const u16*>(src)[1]);
        dst->z = decodeHalf(static_cast<const u16*>(src)[2]);
        dst->w = decodeHalf(static_cast<const u16*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_A32_float:
        dst->x = decodeFloat(static_cast<const u32*>(src)[0]);
        dst->y = decodeFloat(static_cast<const u32*>(src)[1]);
        dst->z = decodeFloat(static_cast<const u32*>(src)[2]);
        dst->w = decodeFloat(static_cast<const u32*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_A32_uInt:
        dst->x = static_cast<f32>(static_cast<const u32*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const u32*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const u32*>(src)[2]);
        dst->w = static_cast<f32>(static_cast<const u32*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_A32_sInt:
        dst->x = static_cast<f32>(static_cast<const s32*>(src)[0]);
        dst->y = static_cast<f32>(static_cast<const s32*>(src)[1]);
        dst->z = static_cast<f32>(static_cast<const s32*>(src)[2]);
        dst->w = static_cast<f32>(static_cast<const s32*>(src)[3]);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R10_G10_B10_A2_sNorm: {
        const u32 packed = static_cast<const u32*>(src)[0];
        dst->x = static_cast<f32>(signExtend(packed, 0x1ff));
        dst->y = static_cast<f32>(signExtend(packed >> 10, 0x1ff));
        dst->z = static_cast<f32>(signExtend(packed >> 20, 0x1ff));
        dst->w = static_cast<f32>(signExtend(packed >> 30, 0x1));
        break;
    }

    default:
        break;
    }

    switch (format) {
    case VertexStreamFormat::cVertexStreamFormat_R8_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_B8_A8_uNorm:
        for (s32 i = 0; i < 4; ++i)
            dst->e[i] /= 255.0f;
        break;

    case VertexStreamFormat::cVertexStreamFormat_R8_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R8_G8_B8_A8_sNorm:
        for (s32 i = 0; i < 4; ++i)
            dst->e[i] = sead::Mathf::clampMin(dst->e[i] / 127.0f, -1.0f);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_uNorm:
    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_uNorm:
        for (s32 i = 0; i < 4; ++i)
            dst->e[i] /= 65535.0f;
        break;

    case VertexStreamFormat::cVertexStreamFormat_R16_G16_sNorm:
    case VertexStreamFormat::cVertexStreamFormat_R16_G16_B16_A16_sNorm:
        for (s32 i = 0; i < 4; ++i)
            dst->e[i] = sead::Mathf::clampMin(dst->e[i] / 32767.0f, -1.0f);
        break;

    case VertexStreamFormat::cVertexStreamFormat_R10_G10_B10_A2_sNorm:
        dst->x = sead::Mathf::clampMin(dst->x / 511.0f, -1.0f);
        dst->y = sead::Mathf::clampMin(dst->y / 511.0f, -1.0f);
        dst->z = sead::Mathf::clampMin(dst->z / 511.0f, -1.0f);
        dst->w = sead::Mathf::clampMin(dst->w, -1.0f);
        break;

    default:
        break;
    }
}

}  // namespace agl
