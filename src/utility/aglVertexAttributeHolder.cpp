#include "utility/aglVertexAttributeHolder.h"
#include "utility/aglPrimitiveShape.h"

namespace agl::utl {

SEAD_SINGLETON_DISPOSER_IMPL(VertexAttributeHolder)

VertexAttributeHolder::VertexAttributeHolder() {}

VertexAttributeHolder::~VertexAttributeHolder() {}

// NON_MATCHING: the compiler hoists the address of a different member to the top of the
// function and keeps it in a callee-saved register until its use, so the temporaries are
// allocated differently. Every call, its arguments, their order and the data written are
// identical, and the generated code has the same size as the original.
void VertexAttributeHolder::initialize(sead::Heap* heap) {
    PrimitiveShape* shape = PrimitiveShape::instance();

    mQuadAttribute.create(1, heap);
    mQuadAttribute.setVertexStream(0, &shape->getQuadVtxBuffer(), 0);
    mQuadAttribute.setUp();

    mCubeAttribute.create(1, heap);
    mCubeAttribute.setVertexStream(0, &shape->getCubeVtxBuffer(), 0);
    mCubeAttribute.setVertexStream(1, &shape->getCubeVtxBuffer(), 1);
    mCubeAttribute.setUp();

    mConeAttribute.create(1, heap);
    mConeAttribute.setVertexStream(0, &shape->getConeVtxBuffer(), 0);
    mConeAttribute.setVertexStream(1, &shape->getConeVtxBuffer(), 1);
    mConeAttribute.setUp();

    mCylinderAttribute.create(1, heap);
    mCylinderAttribute.setVertexStream(0, &shape->getCylinderVtxBuffer(), 0);
    mCylinderAttribute.setVertexStream(1, &shape->getCylinderVtxBuffer(), 1);
    mCylinderAttribute.setUp();

    mCapsuleAttribute.create(1, heap);
    mCapsuleAttribute.setVertexStream(0, &shape->getCapsuleVtxBuffer(), 0);
    mCapsuleAttribute.setVertexStream(1, &shape->getCapsuleVtxBuffer(), 1);
    mCapsuleAttribute.setUp();

    mSphereAttribute.create(1, heap);
    mSphereAttribute.setVertexStream(0, &shape->getSphereVtxBuffer(), 0);
    mSphereAttribute.setVertexStream(1, &shape->getSphereVtxBuffer(), 1);
    mSphereAttribute.setUp();

    // The flat primitives feed their texture coordinate stream to the second location.
    mQuadTriangleAttribute.create(1, heap);
    mQuadTriangleAttribute.setVertexStream(0, &shape->getQuadTriangleVtxBuffer(), 0);
    mQuadTriangleAttribute.setVertexStream(1, &shape->getQuadTriangleVtxBuffer(), 2);
    mQuadTriangleAttribute.setUp();

    mCircleAttribute.create(1, heap);
    mCircleAttribute.setVertexStream(0, &shape->getCircleVtxBuffer(), 0);
    mCircleAttribute.setVertexStream(1, &shape->getCircleVtxBuffer(), 2);
    mCircleAttribute.setUp();

    // The position-only attributes only need the position stream of their primitive.
    mCubePositionAttribute.create(1, heap);
    mCubePositionAttribute.setVertexStream(0, &shape->getCubeVtxBuffer(), 0);
    mCubePositionAttribute.setUp();

    mSpherePositionAttribute.create(1, heap);
    mSpherePositionAttribute.setVertexStream(0, &shape->getSphereVtxBuffer(), 0);
    mSpherePositionAttribute.setUp();

    mPyramidPositionAttribute.create(1, heap);
    mPyramidPositionAttribute.setVertexStream(0, &shape->getPyramidVtxBuffer(), 0);
    mPyramidPositionAttribute.setUp();

    mPyramidAttribute.create(1, heap);
    mPyramidAttribute.setVertexStream(0, &shape->getPyramidVtxBuffer(), 0);
    mPyramidAttribute.setVertexStream(1, &shape->getPyramidVtxBuffer(), 1);
    mPyramidAttribute.setUp();
}

}  // namespace agl::utl
