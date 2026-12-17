#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl::sdw {

/// A shadow frustum: a set of polytopes built from the view frustum's clip planes.
class ShadowFrustum {
public:
    class Polytope;

    /// One face of a polytope, described by a point list.
    class Polygon {
        friend class Polytope;

    private:
        s32 mCapacity;            // 0x00
        sead::Vector3f* mPoints;  // 0x08
        s32 mNum;                 // 0x10
    };

    /// A closed hull made of polygons.
    class Polytope {
    public:
        ~Polytope();

    private:
        sead::Buffer<Polygon*> mPolygons;  // 0x00
        s32 mNum;                          // 0x10
    };

    ShadowFrustum();

    void initialize(sead::Heap* heap);
    void resetPolytope();

private:
    Polytope mPolytopes[3];  // 0x00
    s32 mState;              // 0x48

public:
    sead::Vector3f mVertices[4];  // 0x4c
    sead::Vector3f mInterPoints[2];
    // 0x94
    sead::Vector3f mNearPoint;
    sead::Vector3f mFarPoint;
    /// The distance the frustum currently spans.
    f32 mDistance;  // 0xac
    /// The smallest distance the frustum is allowed to span.
    f32 mMinDistance = 0.05f;  // 0xb0
};
KSYS_CHECK_SIZE_NX150(ShadowFrustum, 0xb8);

}  // namespace agl::sdw
