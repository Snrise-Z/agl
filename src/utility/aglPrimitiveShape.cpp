#include "utility/aglPrimitiveShape.h"

namespace agl::utl {

SEAD_SINGLETON_DISPOSER_IMPL(PrimitiveShape)

// NON_MATCHING: the compiler chooses a different member address to keep in the callee-saved
// register that survives the constructor calls, so the vtable stores and the address computations
// are scheduled differently. The sequence of constructor calls is identical.
PrimitiveShape::PrimitiveShape() {}

// NON_MATCHING: the compiler keeps the addresses of the index streams of the current primitive in
// an extra callee-saved register across the destructor calls, so they are derived from the object
// pointer fewer times. The sequence of destructor calls is identical.
PrimitiveShape::~PrimitiveShape() {}

void PrimitiveShape::initialize(sead::Heap* heap) {
    setUpStreamQuad_(heap);
    setUpStreamQuadTriangle_(heap);
    setUpStreamCube_(heap);
    setUpStreamPyramid_(heap);
    setUpStreamCircle_(32, heap);
    setUpStreamSphere_(32, 16, heap);
    setUpStreamHemisphere_(32, 16, heap);
    setUpStreamCylinder_(32, 16, heap);
    setUpStreamCapsule_(32, 8, 8, heap);
    setUpStreamCone_(32, 16, heap);
    setUpStreamTorus_(32, 32, heap, 1.0f / 3.0f, 1.0f / 6.0f, 0, 1);
}

}  // namespace agl::utl
