#pragma once

#include <basis/seadTypes.h>
#include <container/seadSafeArray.h>

namespace agl::lght {

/// Spherical harmonics coefficients (27 floats).
class SH {
public:
    void fillZero();

    sead::SafeArray<f32, 27> mCoeffs;
};

}  // namespace agl::lght
