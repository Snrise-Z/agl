#pragma once

#include <basis/seadTypes.h>
#include <container/seadSafeArray.h>
#include <gfx/seadColor.h>
#include <math/seadVector.h>

namespace agl::lght {

class SH;

/// Helpers to convert spherical harmonics coefficients to the format the GPU expects.
class SHUtil {
public:
    /// The number of float4 values the SH2RGB shader reads the coefficients from.
    static constexpr s32 kSHVec4Num = 7;

    static void fillZero(sead::SafeArray<f32, 27>* coeffs);
    /// Copies the coefficients \a num of \a values, i.e. all 27 of them, into \a dst.
    static void copy(sead::SafeArray<f32, 27>* dst, const f32* values, u32 num);
    static u32 getSHVec4ArraySize(const SH& sh);
    static void getSHVec4Array(sead::Vector4f* array, u32 num, const SH& sh,
                               const sead::Color4f& color);

    /// Packs the coefficients of the three SH bands into the float4 values the SH2RGB shader
    /// evaluates: the linear terms and the constant term of each color channel, the quadratic
    /// terms of each color channel, and the remaining quadratic terms followed by a constant one.
    static void getSH2RgbVec4Array(sead::Vector4f* array, u32 num, const f32* coeffs, u32 coeff_num,
                                   const sead::Color4f& color);

    /// Sets the coefficients to a uniform (band 0 only) color scaled by `color`.
    static void setConstantColor(sead::SafeArray<f32, 27>* coeffs, const sead::Color4f& color);

    /// Stores the linear interpolation between the coefficients `a` and `b` by `rate` into `dst`.
    static void getLerp(sead::SafeArray<f32, 27>* dst, const sead::SafeArray<f32, 27>& a,
                        const sead::SafeArray<f32, 27>& b, f32 rate);
};

}  // namespace agl::lght
