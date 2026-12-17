#include "lght/aglSHUtil.h"

#include <cstring>

#include "lght/aglSH.h"

namespace agl::lght {

namespace {

// The convolution factors of the three spherical harmonics bands, as used by the SH2RGB shader.
// One coefficient set holds the 9 coefficients of a single color channel: the constant term, the
// three linear terms and the five quadratic terms, in that order.
constexpr f32 kBand0Factor = 0.28175688f;
constexpr f32 kBand1Factor = 0.32534343f;
constexpr f32 kBand2Factor = 0.27280876f;
constexpr f32 kBand2ZFactor = 0.07875311f;
constexpr f32 kBand2Z2Factor = 0.23625931f;
constexpr f32 kBand2XY2Factor = 0.13640438f;

}  // namespace

void SHUtil::fillZero(sead::SafeArray<f32, 27>* coeffs) {
    memset(coeffs, 0, sizeof(sead::SafeArray<f32, 27>));
}

void SHUtil::copy(sead::SafeArray<f32, 27>* dst, const f32* values, u32 num) {
    SEAD_ASSERT(num <= static_cast<u32>(dst->size()));
    memcpy(dst->getBufferPtr(), values, dst->getByteSize());
}

u32 SHUtil::getSHVec4ArraySize(const SH&) {
    return kSHVec4Num;
}

void SHUtil::getSHVec4Array(sead::Vector4f* array, u32 num, const SH& sh,
                            const sead::Color4f& color) {
    getSH2RgbVec4Array(array, num, sh.mCoeffs.getBufferPtr(), static_cast<u32>(sh.mCoeffs.size()),
                       color);
}

void SHUtil::getSH2RgbVec4Array(sead::Vector4f* array, u32, const f32* coeffs, u32,
                                const sead::Color4f& color) {
    // The shader evaluates, for each color channel,
    //   color * (kBand0Factor * c0 + kBand1Factor * (c3 * x + c1 * y + c2 * z)
    //            + kBand2Factor * (c4 * xy + c5 * yz + c7 * xz)
    //            + kBand2ZFactor * c6 * (3 * z * z - 1) + kBand2XY2Factor * c8 * (x * x - y * y))
    // so the coefficients are scaled by the channel color and distributed over the float4 values:
    // the constant term absorbs the -1 of the z band, whose z * z part stays with the other
    // quadratic terms. The channels of sead::Color4f are stored contiguously.
    const f32* channel_colors = &color.r;

    for (s32 channel = 0; channel < 3; channel++) {
        const f32* c = &coeffs[channel * 9];
        const f32 col = channel_colors[channel];

        sead::Vector4f& linear = array[channel];
        linear.x = col * (kBand1Factor * c[3]);
        linear.y = col * (kBand1Factor * c[1]);
        linear.z = col * (kBand1Factor * c[2]);
        linear.w = col * (kBand0Factor * c[0] - kBand2ZFactor * c[6]);

        sead::Vector4f& quadratic = array[channel + 3];
        quadratic.x = col * (kBand2Factor * c[4]);
        quadratic.y = col * (kBand2Factor * c[5]);
        quadratic.z = col * (kBand2Z2Factor * c[6]);
        quadratic.w = col * (kBand2Factor * c[7]);
    }

    array[6].x = color.r * (kBand2XY2Factor * coeffs[8]);
    array[6].y = color.g * (kBand2XY2Factor * coeffs[17]);
    array[6].z = color.b * (kBand2XY2Factor * coeffs[26]);
    array[6].w = 1.0f;
}

void SHUtil::setConstantColor(sead::SafeArray<f32, 27>* coeffs, const sead::Color4f& color) {
    fillZero(coeffs);

    f32* c = coeffs->getBufferPtr();
    c[0] = color.r;
    c[9] = color.g;
    c[18] = color.b;
}

void SHUtil::getLerp(sead::SafeArray<f32, 27>* dst, const sead::SafeArray<f32, 27>& a,
                     const sead::SafeArray<f32, 27>& b, f32 rate) {
    f32* out = dst->getBufferPtr();
    const f32* a_coeffs = a.getBufferPtr();
    const f32* b_coeffs = b.getBufferPtr();

    for (s32 i = 0; i < 27; i++)
        out[i] = a_coeffs[i] + (b_coeffs[i] - a_coeffs[i]) * rate;
}

}  // namespace agl::lght
