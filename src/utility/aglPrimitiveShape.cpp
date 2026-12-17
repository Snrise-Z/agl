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

// NON_MATCHING: identical logic; the compiler reserves a separate stack slot for every
// temporary GPU memory address object instead of overlapping them, so the frame is larger and the
// local vertex array sits at a different offset, and a few registers are allocated differently.
void PrimitiveShape::setUpStreamQuad_(sead::Heap* heap) {
    mQuadVtxMemBlock.allocBuffer_(sizeof(Vertex) * 4, heap, 8, MemoryAttribute::Default);
    GPUMemAddr<Vertex> vtxAddr(mQuadVtxMemBlock, 0);
    Vertex vtx[4] = {
        {{-0.5f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{0.5f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{-0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
    };
    for (s32 i = 0; i < 4; i++)
        reinterpret_cast<Vertex*>(mQuadVtxMemBlock.getAlignmentAddress())[i] = vtx[i];

    mQuadVtxBuffer.setUpBuffer(GPUMemAddr<Vertex>(mQuadVtxMemBlock, 0).getVoidAddr(),
                               sizeof(Vertex), sizeof(Vertex) * 4);
    mQuadVtxBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float, 0,
                               false);
    mQuadVtxBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float,
                               sizeof(sead::Vector3f), false);
    mQuadVtxBuffer.setUpStream(2, VertexStreamFormat::cVertexStreamFormat_R32_G32_float,
                               sizeof(sead::Vector3f) * 2, false);

    static const u16 cSolidIdx[6] = {0, 2, 1, 1, 2, 3};
    static const u16 cWiredIdx[4] = {0, 1, 3, 2};
    mQuadIdxMemBlock[0].allocBuffer_(sizeof(cSolidIdx), heap, 4, MemoryAttribute::Default);
    GPUMemAddr<u16> solidAddr(mQuadIdxMemBlock[0], 0);
    for (s32 i = 0; i < 6; i++)
        reinterpret_cast<u16*>(mQuadIdxMemBlock[0].getAlignmentAddress())[i] = cSolidIdx[i];
    mQuadIdxStream[0].setUpStream_(GPUMemAddr<u16>(mQuadIdxMemBlock[0], 0).getVoidAddr(),
                                   cIndexStreamFormat_U16, 6);

    mQuadIdxMemBlock[1].allocBuffer_(sizeof(cWiredIdx), heap, 4, MemoryAttribute::Default);
    GPUMemAddr<u16> wiredAddr(mQuadIdxMemBlock[1], 0);
    for (s32 i = 0; i < 4; i++)
        reinterpret_cast<u16*>(mQuadIdxMemBlock[1].getAlignmentAddress())[i] = cWiredIdx[i];
    mQuadIdxStream[1].setUpStream_(GPUMemAddr<u16>(mQuadIdxMemBlock[1], 0).getVoidAddr(),
                                   cIndexStreamFormat_U16, 4);
    mQuadIdxStream[1].setDrawPrimitive(NVN_DRAW_PRIMITIVE_LINE_LOOP);
}

// NON_MATCHING: identical logic; the temporary GPU memory address objects and the local vertex
// array are given different stack slots, so the frame is larger and the offsets differ, and a few
// registers are allocated differently.
void PrimitiveShape::setUpStreamQuadTriangle_(sead::Heap* heap) {
    mQuadTriangleVtxMemBlock.allocBuffer_(sizeof(Vertex) * 3, heap, 8, MemoryAttribute::Default);
    GPUMemAddr<Vertex> vtxAddr(mQuadTriangleVtxMemBlock, 0);
    Vertex vtx[3] = {
        {{-0.5f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{1.5f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {2.0f, 0.0f}},
        {{-0.5f, -1.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 2.0f}},
    };
    for (s32 i = 0; i < 3; i++)
        reinterpret_cast<Vertex*>(mQuadTriangleVtxMemBlock.getAlignmentAddress())[i] = vtx[i];

    mQuadTriangleVtxBuffer.setUpBuffer(
        GPUMemAddr<Vertex>(mQuadTriangleVtxMemBlock, 0).getVoidAddr(), sizeof(Vertex),
        sizeof(Vertex) * 3);
    mQuadTriangleVtxBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float,
                                       0, false);
    mQuadTriangleVtxBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float,
                                       sizeof(sead::Vector3f), false);
    mQuadTriangleVtxBuffer.setUpStream(2, VertexStreamFormat::cVertexStreamFormat_R32_G32_float,
                                       sizeof(sead::Vector3f) * 2, false);

    static const u16 cSolidIdx[3] = {0, 2, 1};
    static const u16 cWiredIdx[3] = {0, 2, 1};
    mQuadTriangleIdxMemBlock[0].allocBuffer_(sizeof(cSolidIdx), heap, 4, MemoryAttribute::Default);
    GPUMemAddr<u16> solidAddr(mQuadTriangleIdxMemBlock[0], 0);
    for (s32 i = 0; i < 3; i++)
        reinterpret_cast<u16*>(mQuadTriangleIdxMemBlock[0].getAlignmentAddress())[i] = cSolidIdx[i];
    mQuadTriangleIdxStream[0].setUpStream_(
        GPUMemAddr<u16>(mQuadTriangleIdxMemBlock[0], 0).getVoidAddr(), cIndexStreamFormat_U16, 3);

    mQuadTriangleIdxMemBlock[1].allocBuffer_(sizeof(cWiredIdx), heap, 4, MemoryAttribute::Default);
    GPUMemAddr<u16> wiredAddr(mQuadTriangleIdxMemBlock[1], 0);
    for (s32 i = 0; i < 3; i++)
        reinterpret_cast<u16*>(mQuadTriangleIdxMemBlock[1].getAlignmentAddress())[i] = cWiredIdx[i];
    mQuadTriangleIdxStream[1].setUpStream_(
        GPUMemAddr<u16>(mQuadTriangleIdxMemBlock[1], 0).getVoidAddr(), cIndexStreamFormat_U16, 3);
    mQuadTriangleIdxStream[1].setDrawPrimitive(NVN_DRAW_PRIMITIVE_LINE_LOOP);
}

// The cube is made of six quads, one per face, with four vertices each. The faces are ordered
// -x, +x, -y, +y, -z, +z and the vertices of each face are ordered by their texture coordinate.
static const u16 cCubeSolidIdx[] = {
    0,  1,  2,  2,  1,  3,  4,  5,  6,  6,  5,  7,  8,  9,  10, 10, 9,  11,
    12, 13, 14, 14, 13, 15, 16, 17, 18, 18, 17, 19, 20, 21, 22, 22, 21, 23,
};
static const u16 cCubeWiredIdx[] = {
    0,  1,  0,  2,  3,  1,  3,  2,  4,  5,  4,  6,  7,  5,  7,  6,  8,  9,  8,  10, 11, 9,  11, 10,
    12, 13, 12, 14, 15, 13, 15, 14, 16, 17, 16, 18, 19, 17, 19, 18, 20, 21, 20, 22, 23, 21, 23, 22,
};

static const u16 cPyramidSolidIdx[] = {0, 1, 2, 1, 3, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static const u16 cPyramidWiredIdx[] = {0, 1, 1, 2, 2,  3,  3,  0,  4,  5,  5,  6,  6,  4,  7,  8,
                                       8, 9, 9, 7, 10, 11, 11, 12, 12, 10, 13, 14, 14, 15, 15, 13};

// The pyramid is made of the base quad followed by the four triangular sides; the sides are
// ordered around the base and their vertices are ordered by their texture coordinate.
// NON_MATCHING: identical logic; the temporary GPU memory address objects and the local vertex
// array are given different stack slots, so the frame is larger and the offsets differ, and the
// pyramid vertex constants are scheduled in a different order.
void PrimitiveShape::setUpStreamPyramid_(sead::Heap* heap) {
    mPyramidVtxMemBlock.allocBuffer_(sizeof(Vertex) * 16, heap, 8, MemoryAttribute::Default);
    GPUMemAddr<Vertex> vtxAddr(mPyramidVtxMemBlock, 0);
    Vertex vtx[16] = {
        {{0.0f, -0.0f, -0.5f}, {0.0f, -1.0f, 0.0f}, {0.5f, 1.0f}},
        {{0.5f, -0.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {1.0f, 0.5f}},
        {{-0.5f, -0.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.5f}},
        {{0.0f, -0.0f, 0.5f}, {0.0f, -1.0f, 0.0f}, {0.5f, 0.0f}},
        {{0.0f, -0.0f, -0.5f}, {-0.5773503f, 0.5773503f, -0.5773503f}, {0.0f, 1.0f}},
        {{-0.5f, -0.0f, 0.0f}, {-0.5773503f, 0.5773503f, -0.5773503f}, {1.0f, 1.0f}},
        {{0.0f, 0.5f, 0.0f}, {-0.5773503f, 0.5773503f, -0.5773503f}, {0.5f, 0.0f}},
        {{-0.5f, -0.0f, 0.0f}, {-0.5773503f, 0.5773503f, 0.5773503f}, {0.0f, 1.0f}},
        {{0.0f, -0.0f, 0.5f}, {-0.5773503f, 0.5773503f, 0.5773503f}, {1.0f, 1.0f}},
        {{0.0f, 0.5f, 0.0f}, {-0.5773503f, 0.5773503f, 0.5773503f}, {0.5f, 0.0f}},
        {{0.0f, -0.0f, 0.5f}, {0.5773503f, 0.5773503f, 0.5773503f}, {0.0f, 1.0f}},
        {{0.5f, -0.0f, 0.0f}, {0.5773503f, 0.5773503f, 0.5773503f}, {1.0f, 1.0f}},
        {{0.0f, 0.5f, 0.0f}, {0.5773503f, 0.5773503f, 0.5773503f}, {0.5f, 0.0f}},
        {{0.5f, -0.0f, 0.0f}, {0.5773503f, 0.5773503f, -0.5773503f}, {0.0f, 1.0f}},
        {{0.0f, -0.0f, -0.5f}, {0.5773503f, 0.5773503f, -0.5773503f}, {1.0f, 1.0f}},
        {{0.0f, 0.5f, 0.0f}, {0.5773503f, 0.5773503f, -0.5773503f}, {0.5f, 0.0f}},
    };
    for (s32 i = 0; i < 16; i++)
        reinterpret_cast<Vertex*>(mPyramidVtxMemBlock.getAlignmentAddress())[i] = vtx[i];

    mPyramidVtxBuffer.setUpBuffer(GPUMemAddr<Vertex>(mPyramidVtxMemBlock, 0).getVoidAddr(),
                                  sizeof(Vertex), sizeof(Vertex) * 16);
    mPyramidVtxBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float, 0,
                                  false);
    mPyramidVtxBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float,
                                  sizeof(sead::Vector3f), false);
    mPyramidVtxBuffer.setUpStream(2, VertexStreamFormat::cVertexStreamFormat_R32_G32_float,
                                  sizeof(sead::Vector3f) * 2, false);

    mPyramidIdxMemBlock[0].allocBuffer_(sizeof(cPyramidSolidIdx), heap, 4,
                                        MemoryAttribute::Default);
    GPUMemAddr<u16> solidAddr(mPyramidIdxMemBlock[0], 0);
    for (s32 i = 0; i < 18; i++)
        reinterpret_cast<u16*>(mPyramidIdxMemBlock[0].getAlignmentAddress())[i] =
            cPyramidSolidIdx[i];
    mPyramidIdxStream[0].setUpStream_(GPUMemAddr<u16>(mPyramidIdxMemBlock[0], 0).getVoidAddr(),
                                      cIndexStreamFormat_U16, 18);

    mPyramidIdxMemBlock[1].allocBuffer_(sizeof(cPyramidWiredIdx), heap, 4,
                                        MemoryAttribute::Default);
    GPUMemAddr<u16> wiredAddr(mPyramidIdxMemBlock[1], 0);
    for (s32 i = 0; i < 32; i++)
        reinterpret_cast<u16*>(mPyramidIdxMemBlock[1].getAlignmentAddress())[i] =
            cPyramidWiredIdx[i];
    mPyramidIdxStream[1].setUpStream_(GPUMemAddr<u16>(mPyramidIdxMemBlock[1], 0).getVoidAddr(),
                                      cIndexStreamFormat_U16, 32);
    mPyramidIdxStream[1].setDrawPrimitive(NVN_DRAW_PRIMITIVE_LINES);
}

// NON_MATCHING: identical logic; the temporary GPU memory address objects and the local vertex
// array are given different stack slots, so the frame is larger and the offsets differ, and a few
// registers are allocated differently.
void PrimitiveShape::setUpStreamCube_(sead::Heap* heap) {
    mCubeVtxMemBlock.allocBuffer_(sizeof(Vertex) * 24, heap, 8, MemoryAttribute::Default);
    GPUMemAddr<Vertex> vtxAddr(mCubeVtxMemBlock, 0);
    Vertex vtx[24] = {
        {{-0.5f, 0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
        {{-0.5f, 0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
        {{-0.5f, -0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}},
        {{-0.5f, -0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
        {{0.5f, 0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
        {{0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
        {{0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f}},
        {{-0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}, {1.0f, 0.0f}},
        {{0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}, {0.0f, 1.0f}},
        {{-0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
        {{0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
        {{-0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}},
        {{-0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}},
        {{-0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f}},
        {{0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {1.0f, 0.0f}},
        {{-0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{-0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
        {{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
    };
    for (s32 i = 0; i < 24; i++)
        reinterpret_cast<Vertex*>(mCubeVtxMemBlock.getAlignmentAddress())[i] = vtx[i];

    mCubeVtxBuffer.setUpBuffer(GPUMemAddr<Vertex>(mCubeVtxMemBlock, 0).getVoidAddr(),
                               sizeof(Vertex), sizeof(Vertex) * 24);
    mCubeVtxBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float, 0,
                               false);
    mCubeVtxBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float,
                               sizeof(sead::Vector3f), false);
    mCubeVtxBuffer.setUpStream(2, VertexStreamFormat::cVertexStreamFormat_R32_G32_float,
                               sizeof(sead::Vector3f) * 2, false);

    mCubeIdxMemBlock[0].allocBuffer_(sizeof(cCubeSolidIdx), heap, 4, MemoryAttribute::Default);
    GPUMemAddr<u16> solidAddr(mCubeIdxMemBlock[0], 0);
    for (s32 i = 0; i < 36; i++)
        reinterpret_cast<u16*>(mCubeIdxMemBlock[0].getAlignmentAddress())[i] = cCubeSolidIdx[i];
    mCubeIdxStream[0].setUpStream_(GPUMemAddr<u16>(mCubeIdxMemBlock[0], 0).getVoidAddr(),
                                   cIndexStreamFormat_U16, 36);

    mCubeIdxMemBlock[1].allocBuffer_(sizeof(cCubeWiredIdx), heap, 4, MemoryAttribute::Default);
    GPUMemAddr<u16> wiredAddr(mCubeIdxMemBlock[1], 0);
    for (s32 i = 0; i < 48; i++)
        reinterpret_cast<u16*>(mCubeIdxMemBlock[1].getAlignmentAddress())[i] = cCubeWiredIdx[i];
    mCubeIdxStream[1].setUpStream_(GPUMemAddr<u16>(mCubeIdxMemBlock[1], 0).getVoidAddr(),
                                   cIndexStreamFormat_U16, 48);
    mCubeIdxStream[1].setDrawPrimitive(NVN_DRAW_PRIMITIVE_LINES);
}

// NON_MATCHING: identical logic; the compiler passes the local GPU memory address to
// setupVtxBufferCircle directly instead of copying it into a fresh argument object, so one of the
// address constructor calls is missing, and the loop indices are kept in different registers.
void PrimitiveShape::setUpStreamCircle_(u32 sliceNum, sead::Heap* heap) {
    mCircleVtxMemBlock.allocBuffer_(sizeof(Vertex) * (sliceNum + 1), heap, 8,
                                    MemoryAttribute::Default);
    GPUMemAddr<Vertex> vtxAddr(mCircleVtxMemBlock, 0);
    setupVtxBufferCircle(&mCircleVtxBuffer, vtxAddr, sliceNum);

    for (u32 quality = 0; quality < 3; quality++) {
        const u32 slice = sliceNum >> quality;

        mCircleIdxMemBlock[quality][0].allocBuffer_(sizeof(u16) * slice * 3, heap, 4,
                                                    MemoryAttribute::Default);
        GPUMemAddr<u16> solidAddr(mCircleIdxMemBlock[quality][0], 0);
        setupIdxStreamCircle_(&mCircleIdxStream[quality][0], solidAddr, sliceNum, DrawType::Solid,
                              static_cast<Quality>(quality));

        mCircleIdxMemBlock[quality][1].allocBuffer_(sizeof(u16) * slice * 4, heap, 4,
                                                    MemoryAttribute::Default);
        GPUMemAddr<u16> wiredAddr(mCircleIdxMemBlock[quality][1], 0);
        setupIdxStreamCircle_(&mCircleIdxStream[quality][1], wiredAddr, sliceNum, DrawType::Wired,
                              static_cast<Quality>(quality));

        mCircleIdxMemBlock[quality][2].allocBuffer_(sizeof(u16) * slice, heap, 4,
                                                    MemoryAttribute::Default);
        GPUMemAddr<u16> pointsAddr(mCircleIdxMemBlock[quality][2], 0);
        setupIdxStreamCircle_(&mCircleIdxStream[quality][2], pointsAddr, sliceNum, DrawType::Points,
                              static_cast<Quality>(quality));
    }
}

}  // namespace agl::utl
