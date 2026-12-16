#pragma once

#include <math/seadVector.h>

namespace agl::pfx {

/// One vertex of the spiral the auto exposure histogram is visualized with.
struct AutoExposureVtx {
    sead::Vector3f mPosition;
};

}  // namespace agl::pfx
