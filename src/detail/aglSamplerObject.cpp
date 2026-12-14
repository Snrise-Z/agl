#include "detail/aglSamplerObject.h"

namespace agl::detail {

SamplerObject::SamplerObject()
    : mBorderColor{0.0f, 0.0f, 0.0f, 1.0f}, mLodClampMin(0.0f), mLodClampMax(14.0f), mLodBias(0.0f),
      mMagFilter(1), mMinFilter(1), mMipFilter(2), mWrapModeS(7), mWrapModeT(7), mWrapModeR(7),
      mMaxAnisotropy(1), mCompareFunc(1) {}

}  // namespace agl::detail
