#pragma once

#include <heap/seadDisposer.h>
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl::utl {

/// The vertex attributes the primitives of PrimitiveShape are drawn with. initialize creates the
/// attribute of every primitive vertex buffer.
// TODO: only the attributes of the quad and the circle primitives are named; the attributes of
// the other primitives are not decompiled yet.
class VertexAttributeHolder {
    SEAD_SINGLETON_DISPOSER(VertexAttributeHolder)

public:
    VertexAttributeHolder();
    virtual ~VertexAttributeHolder();

    void initialize(sead::Heap* heap);

    /// The attribute of the quad primitive, the rectangle covering the unit quad.
    const VertexAttribute& getQuadAttribute() const { return mQuadAttribute; }

    /// The attribute of the quad triangle primitive, the two triangles covering the unit quad.
    const VertexAttribute& getQuadTriangleAttribute() const { return mQuadTriangleAttribute; }

    /// The attribute of the circle primitive, the disc the radial blur pass is drawn with.
    const VertexAttribute& getCircleAttribute() const { return mCircleAttribute; }

private:
    u8 _28[0xd48 - 0x28];                    // 0x28, the attributes of the other primitives
    VertexAttribute mQuadAttribute;          // 0xd48
    VertexAttribute mQuadTriangleAttribute;  // 0xf28
    VertexAttribute mCircleAttribute;        // 0x1108
    u8 _12e8[0x16a8 - 0x12e8];               // 0x12e8, the attributes of the other primitives
};
KSYS_CHECK_SIZE_NX150(VertexAttributeHolder, 0x16a8);

}  // namespace agl::utl
