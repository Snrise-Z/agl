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

    /// The attribute of the cylinder primitive, the mesh the cylinder occlusion queries and the
    /// shadow mask cylinders are drawn with.
    const VertexAttribute& getCylinderAttribute() const { return mCylinderAttribute; }

    /// The attribute of the sphere primitive without normals, the sphere the glare seed pass
    /// draws its round seeds with.
    const VertexAttribute& getSpherePositionAttribute() const { return mSpherePositionAttribute; }

private:
    /// The attributes of the primitives that are drawn lit: the position goes to attribute
    /// location 0, the normal (or the texture coordinate, for the flat primitives) to the second
    /// location they are created with.
    VertexAttribute mCubePositionAttribute;     // 0x028, position only
    VertexAttribute mCubeAttribute;             // 0x208
    VertexAttribute mConeAttribute;             // 0x3e8
    VertexAttribute mCylinderAttribute;         // 0x5c8
    VertexAttribute mCapsuleAttribute;          // 0x7a8
    VertexAttribute mSpherePositionAttribute;   // 0x988, position only
    VertexAttribute mSphereAttribute;           // 0xb68
    VertexAttribute mQuadAttribute;             // 0xd48
    VertexAttribute mQuadTriangleAttribute;     // 0xf28
    VertexAttribute mCircleAttribute;           // 0x1108
    VertexAttribute mPyramidPositionAttribute;  // 0x12e8, position only
    VertexAttribute mPyramidAttribute;          // 0x14c8
};
KSYS_CHECK_SIZE_NX150(VertexAttributeHolder, 0x16a8);

}  // namespace agl::utl
