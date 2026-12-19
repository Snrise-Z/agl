#include "effect/aglFxOcclusionRenderer.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>

namespace agl::fx {

// NON_MATCHING: the GPU address temporary that setUpBuffer is given is copied into a separate
// stack slot instead of reusing the address object's storage, which also shifts the stack slots of
// the two unused address objects. All calls and stores are identical.
void OcclusionRenderer::ClearBufVtxStream::initialize(sead::Heap* heap) {
    mVertexMemBlock.allocBuffer_(sizeof(u32), heap, sizeof(u32), MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase vertex_addr(mVertexMemBlock, 0);
    mIndexMemBlock.allocBuffer_(sizeof(u16), heap, 4, MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase index_addr(mIndexMemBlock, 0);

    mVertexAttribute.create(1, heap);

    // The clear pass draws a single point at the origin.
    *reinterpret_cast<u32*>(mVertexMemBlock.getAlignmentAddress()) = 0;

    mVertexBuffer.setUpBuffer(GPUMemAddrBase(mVertexMemBlock, 0).getVoidAddr(), sizeof(u32),
                              sizeof(u32));
    mVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_uInt, 0, false);
    mVertexAttribute.setVertexStream(0, &mVertexBuffer, 0);
    mVertexAttribute.setUp();

    mIndexStream.setUpStream_(GPUMemAddrBase(mIndexMemBlock, 0).getVoidAddr(),
                              cIndexStreamFormat_U16, 1);
    mIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_POINTS);
}

// NON_MATCHING: the float index of each vertex and the angle it scales are computed at a different
// point of the loop and use different registers than the original; the control flow and all values
// are identical.
void OcclusionRenderer::OcclVtxStream::create(s32 num, s32 subdivision_num, f32 angle) {
    auto getVtx = [](GPUMemBlock<OcclVtx>& block) {
        return reinterpret_cast<OcclVtx*>(block.getAlignmentAddress());
    };
    auto getIndex = [](GPUMemBlock<u16>& block) {
        return reinterpret_cast<u16*>(block.getAlignmentAddress());
    };

    const s32 total = subdivision_num * num;
    const f32 inv_total = 1.0f / static_cast<f32>(total);

    if (num > 0) {
        const f32 angle_step = static_cast<f32>(subdivision_num) * angle;
        const f32 param_step = static_cast<f32>(subdivision_num) * inv_total;
        for (s32 i = 0; i < num; ++i) {
            const f32 fi = static_cast<f32>(i);
            OcclVtx& vtx = getVtx(mVertexMemBlock)[i];
            vtx.mParam = param_step * fi;
            vtx.mCos = sead::Mathf::cos(angle_step * fi);
            vtx.mSin = sead::Mathf::sin(angle_step * fi);
            getIndex(mIndexMemBlock)[i] = static_cast<u16>(i);
        }
    }

    // The ring is normalized by the sine-weighted length of the samples that face the camera.
    mNorm = 0.0f;
    const f32 sin_angle = sead::Mathf::sin(angle);
    const f32 cos_angle = sead::Mathf::cos(angle);
    f32 accum_sin = 0.0f;
    f32 accum_cos = 1.0f;
    for (s32 i = 0; i < total; ++i) {
        const f32 next_cos = cos_angle * accum_cos - sin_angle * accum_sin;
        if (next_cos > 0.0f)
            mNorm += static_cast<f32>(i) * inv_total * next_cos;
        accum_sin = sin_angle * accum_cos + cos_angle * accum_sin;
        accum_cos = next_cos;
    }
    mNorm = 1.0f / mNorm;

    mVertexBuffer.setUpBuffer(GPUMemAddrBase(mVertexMemBlock, 0).getVoidAddr(), sizeof(OcclVtx),
                              sizeof(OcclVtx) * num);
    mVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_float, 0, false);
    mVertexBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_float, 4, false);
    mVertexBuffer.setUpStream(2, VertexStreamFormat::cVertexStreamFormat_R32_float, 8, false);
    mVertexAttribute.setVertexStream(0, &mVertexBuffer, 0);
    mVertexAttribute.setVertexStream(1, &mVertexBuffer, 1);
    mVertexAttribute.setVertexStream(2, &mVertexBuffer, 2);
    mVertexAttribute.setUp();

    mIndexStream.setUpStream_(GPUMemAddrBase(mIndexMemBlock, 0).getVoidAddr(),
                              cIndexStreamFormat_U16, num);
    mIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_POINTS);
}

f32 OcclusionRenderer::getOcclusionRate(s32 index) const {
    // The rate was written by the GPU, so the cache line has to be invalidated before it is read.
    const GPUMemAddrBase image_addr(mContexts[index].mTargets[0].mImageMemAddr, 0);
    image_addr.flushCPUCache(sizeof(f32));

    // The original maps the memory pool without checking the address first.
    const GPUMemAddrBase& addr = mContexts[index].mTargets[0].mImageMemAddr;
    u8* image = reinterpret_cast<u8*>(
        nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(addr.getVoidAddr().mMemoryPool)));
    image += addr.getVoidAddr().mAlignmentAddr;
    return *reinterpret_cast<const f32*>(image);
}

f32 OcclusionRenderer::getCoreOcclusionRate(s32 index) const {
    // The core rate is the second component of the target image.
    const u8* image = mContexts[index].mTargets[0].mImageMemAddr.getAlignmentAddress();
    const GPUMemAddrBase core_addr(mContexts[index].mTargets[0].mImageMemAddr, sizeof(f32));
    core_addr.flushCPUCache(sizeof(f32));

    return *reinterpret_cast<const f32*>(image + sizeof(f32));
}

}  // namespace agl::fx
