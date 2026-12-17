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
    static void fillZero(sead::SafeArray<f32, 27>* coeffs);
    static void copy(sead::SafeArray<f32, 27>* dst, const sead::SafeArray<f32, 27>& src);
    static u32 getSHVec4ArraySize(const SH& sh);
    static void getSHVec4Array(sead::Vector4f* array, u32 num, const SH& sh,
                               const sead::Color4f& color);
};

}  // namespace agl::lght
