#include "effect/aglFxRadialBlur.h"

namespace agl::fx {

// NON_MATCHING: the four vectors are copied with 32-bit component moves scheduled in a different
// order; the same values are written.
RadialBlur::BlurParameter::BlurParameter()
    : mType(0), mGroup(0), mPriority(0), mBias(10.0f), mAttenuation(0.2f), mIsEnable(true),
      mReserved(0), mIsUseColor(true), mDivideNum(5), mSampleNum(6), mMode(1), mScale(0.5f),
      mIteration(8) {
    mValues[0] = sead::Vector4f::ones;
    mValues[1] = sead::Vector4f::ones;
    mValues[2] = sead::Vector4f::ones;
    mValues[3] = sead::Vector4f::ones;
    mValues[3].w = 0.0f;
}

}  // namespace agl::fx
