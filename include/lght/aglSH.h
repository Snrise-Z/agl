#pragma once

#include <basis/seadTypes.h>
#include <container/seadSafeArray.h>

#include "lght/aglSHUtil.h"

namespace agl::lght {

/// Spherical harmonics coefficients (27 floats).
class SH {
public:
    SH() { SHUtil::fillZero(&mCoeffs); }

    void fillZero();

    sead::SafeArray<f32, 27> mCoeffs;
};

}  // namespace agl::lght
