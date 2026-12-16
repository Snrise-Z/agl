#include "postfx/aglAutoExposureVtxStream.h"

#include <math/seadMathCalcCommon.h>

namespace agl::pfx {

// NON_MATCHING: identical logic; the compiler keeps the temporary GPUMemAddrBase and the
// GPUMemVoidAddr / ConstGPUMemVoidAddr argument of VertexBuffer::setUpBuffer and
// IndexStream::setUpStream_ in separate stack slots instead of reusing one, which shifts the
// stack frame and the scheduling of the angle and radius computation of the spiral loop.
void AutoExposureVtxStream::create(s32 num) {
    if (num > 0) {
        for (s32 i = 0; i < num; i++) {
            AutoExposureVtx* vtx =
                reinterpret_cast<AutoExposureVtx*>(mVertexMemBlock.getAlignmentAddress()) + i;
            const f32 angle = static_cast<f32>(i) * 70.7738f;
            const f32 radius = static_cast<f32>(i) * (0.5f / static_cast<f32>(num));
            vtx->mPosition.x = radius * sead::Mathf::sin(angle);
            vtx->mPosition.y = radius * sead::Mathf::cos(angle);
            vtx->mPosition.z = 0.0f;

            reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[i] = static_cast<u16>(i);
        }
    }

    mVertexBuffer.setUpBuffer(GPUMemAddrBase(mVertexMemBlock, 0).getVoidAddr(),
                              sizeof(AutoExposureVtx), num * sizeof(AutoExposureVtx));
    mVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float, 0,
                              false);
    mVertexAttribute.setVertexStream(0, &mVertexBuffer, 0);
    mVertexAttribute.setUp();

    mIndexStream.setUpStream_(GPUMemAddrBase(mIndexMemBlock, 0).getVoidAddr(),
                              cIndexStreamFormat_U16, num);
    mIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_POINTS);
}

}  // namespace agl::pfx
