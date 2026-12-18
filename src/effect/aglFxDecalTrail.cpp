#include "effect/aglFxDecalTrail.h"

#include "common/aglGPUMemAddr.h"

namespace agl::fx {

// NON_MATCHING: the compiler materialises the address of the uniform block in a different
// callee-saved register and schedules the float conversion of the parameter values differently;
// the same parameters are packed, uploaded and flushed.
void DecalTrail::calc() {
    mNumPoints = 0;

    s32 view_index = mViewIndex;
    if (mFlags & Flag_FlipView) {
        mPrevViewIndex = view_index;
        view_index = 1 - view_index;
        mViewIndex = view_index;
    }

    mUniformBlock.mViewIndex = static_cast<u8>(view_index);
    GPUMemAddrBase gpu_addr(mUniformBlock.mMemAddr, mUniformBlock.mViewStride *
                                                        mUniformBlock.mViewIndex *
                                                        mUniformBlock.mStride);
    mUniformBlock.mGpuAddr = gpu_addr.getAlignmentAddress();

    if (mIsBufferSwitchRequested) {
        mBufferIndex = 1 - mBufferIndex;
        mIsBufferSwitchRequested = false;
    }

    mParam2.x = static_cast<f32>(mNumSegments);
    mParam2.y = static_cast<f32>(2 * mHeadIndex * mVertexStride);
    mParam2.z = static_cast<f32>((mTailIndex - mHeadIndex + mNumWrappedSegments) * mVertexStride);
    mParam2.w = 0.0f;

    mUniformBlock.dcbz(0);
    mUniformBlock.setData_(mUniformBlock.mGpuAddr, 0, &mParam0, 0, 1);
    mUniformBlock.setData_(mUniformBlock.mGpuAddr, 1, &mParam2, 0, 1);
    mUniformBlock.setData_(mUniformBlock.mGpuAddr, 2, &mParam1, 0, 1);

    GPUMemAddrBase flush_addr(mUniformBlock.mMemAddr, mUniformBlock.mViewStride *
                                                          mUniformBlock.mViewIndex *
                                                          mUniformBlock.mStride);
    flush_addr.flushCPUCache(mUniformBlock.mSize);
}

}  // namespace agl::fx
