#include "lyr/aglLayer.h"

#include <math/seadVector.h>

#include "utility/aglDevTools.h"

namespace agl::lyr {

Layer::DebugInfo::DebugInfo()
    : mTimer(0), mAtDistance(utl::DevTools::calcScale(1.0f)), mRotate(0.0f),
      mCameraOffset(0.0f, 0.0f, 0.0f), mPitch(utl::DevTools::calcScale(0.01f)),
      mRoll(utl::DevTools::calcScale(1000.0f)), mFovY(45.0f), mFovX(0.0f), mField0f8(0.0f),
      mAspect(16.0f / 9.0f), mProjection(&mPerspective), mPerspective(), mDirect(), mOrtho(),
      mField370(0), mField378(1.0f), mField37c(1.0f), mScale0380(utl::DevTools::calcScale(0.1f)),
      mScale0384(0.1f), mField388(0), mField38c{0.0f, 0.0f},
      mScale0394(utl::DevTools::calcScale(10.0f)), mField398(0), mField3a0(0), mField3a8(0),
      mField3b0(0), mScale03c0(utl::DevTools::calcScale(10.0f)), mField3c4(0), mText() {
    mField3bc = 0;
    mField3b4[0] = 0.0f;
    mField3b4[1] = 0.0f;
    mCamera.setPos(sead::Vector3f::zero);
    mCamera.setAt(-sead::Vector3f::ez);
    mCamera.updateViewMatrix();
    mCameraBackup = mCamera;
}

}  // namespace agl::lyr
