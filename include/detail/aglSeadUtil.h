#pragma once

#include <basis/seadTypes.h>
#include <math/seadVector.h>

namespace sead {
class Projection;
}

namespace agl::detail {

/// Utilities that adapt sead types to what agl needs.
class SeadUtil {
public:
    /// Reads the near plane, far plane, aspect ratio, field of view and offset of \a projection.
    static void getNearFarAspectFovy(const sead::Projection& projection, f32* near, f32* far,
                                     f32* aspect, f32* fovy, sead::Vector2f* offset);
};

}  // namespace agl::detail
