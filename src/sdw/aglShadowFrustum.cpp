#include "sdw/aglShadowFrustum.h"

namespace agl::sdw {

ShadowFrustum::Polytope::~Polytope() {
    for (s32 i = 0; i < mPolygons.size(); i++) {
        Polygon* polygon = mPolygons[i];
        if (polygon == nullptr)
            continue;

        if (polygon->mPoints != nullptr)
            delete[] polygon->mPoints;
        delete polygon;
    }

    mPolygons.freeBuffer();
}

}  // namespace agl::sdw
