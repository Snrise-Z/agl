#include "lyr/aglLayer.h"

#include <gfx/seadFrameBuffer.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadVector.h>

#include "detail/aglPrivateResource.h"
#include "detail/aglSeadUtil.h"
#include "lyr/aglDrawMethod.h"
#include "lyr/aglRenderInfo.h"
#include "lyr/aglRenderStep.h"
#include "lyr/aglRenderer.h"
#include "utility/aglDevTools.h"

namespace agl::lyr {

sead::LookAtCamera Layer::sDefaultCamera;
sead::PerspectiveProjection Layer::sDefaultProjection;

Layer::DebugInfo::DebugInfo()
    : mTimer(0), mAtDistance(utl::DevTools::calcScale(1.0f)), mRotate(0.0f),
      mCameraOffset(0.0f, 0.0f, 0.0f), mNear(utl::DevTools::calcScale(0.01f)),
      mFar(utl::DevTools::calcScale(1000.0f)), mFovy(45.0f), mOffset(0.0f, 0.0f),
      mAspect(16.0f / 9.0f), mProjection(&mPerspective), mPerspective(), mDirect(), mOrtho(),
      mField370(0), mField378(1.0f), mField37c(1.0f), mScale0380(utl::DevTools::calcScale(0.1f)),
      mScale0384(0.1f), mField388(0), mField38c{0.0f, 0.0f},
      mScale0394(utl::DevTools::calcScale(10.0f)), mField398(0), mTexts(), mField3b0(0),
      mScale03c0(utl::DevTools::calcScale(10.0f)), mField3c4(0), mText() {
    mField3bc = 0;
    mField3b4[0] = 0.0f;
    mField3b4[1] = 0.0f;
    mCamera.setPos(sead::Vector3f::zero);
    mCamera.setAt(-sead::Vector3f::ez);
    mCamera.updateViewMatrix();
    mCameraBackup = mCamera;
}

Layer::Layer()
    : mRenderer(nullptr), mViewport(), mRenderViewport(), mRenderCamera(nullptr),
      mRenderProjection(nullptr),
      mFlags(Flag_Visible | Flag_Enabled | 0x80 | 0x400),  // 0x80 and 0x400 are unknown
      mFlags2(Flag2_HasDebugCamera | 0x40 | 0x80),         // 0x40 and 0x80 are unknown
      mFlags3(0), mField096(0), mDisplayType(0), mForcedDisplayType(0xff), mDisplayMask(0),
      mRenderStep(0), mOrder(0), mJobWeight(0), mClearColor(0.0f, 0.0f, 0.0f, 0.0f),
      mClearDepth(1.0f), mLastDisplayListSize(0), mDebugInfo(nullptr) {
    mDrawJob = nullptr;
    mSubDrawJob = nullptr;
    mGpuCalcJob = nullptr;

    // The default camera is a static object, so its view matrix is only updated here.
    sDefaultCamera.updateViewMatrix();
}

Layer::~Layer() {
    mRenderer->removeLayer(this);

    mRenderSteps.freeBuffer();

    if (mDebugInfo != nullptr) {
        mDebugInfo->mTexts.freeBuffer();
        delete mDebugInfo;
    }
}

// NON_MATCHING: the sead library's SafeStringBase<char>::cEmptyString is not constant-initialised
// in this repository, so clang cannot devirtualise the two no-op assureTerminationImpl_ calls the
// empty-string copy makes on it, which the original devirtualises; the same empty string is
// copied into mText.
void Layer::initialize_(sead::Heap* heap) {
    mRenderSteps.tryAllocBuffer(getRenderStepNum(), heap, 8);

    const s32 num_render_steps = mRenderSteps.size();
    for (s32 i = 0; i != num_render_steps; ++i)
        getRenderStepName(i);

    initializeImpl(heap);

    sead::Heap* const debug_heap = detail::PrivateResource::instance()->getDebugHeap();
    if (debug_heap == nullptr)
        return;

    mDebugInfo = new (debug_heap, 8) DebugInfo();
    mDebugInfo->mTexts.tryAllocBuffer(2, debug_heap, 8);
    updateDebugInfo_(3);
    mDebugInfo->mText = sead::SafeStringBase<char>::cEmptyString;
}

// NON_MATCHING: the compiler keeps the camera vectors in registers, where the original spills
// them to its stack slots, and schedules the projection text's buffer address around the calls
// differently; the same texts are formatted from the same camera and projection values.
void Layer::updateDebugInfo_(u32 flags) {
    if ((flags & 1) != 0) {
        sead::Camera* camera = mRenderCamera != nullptr ? mRenderCamera : &sDefaultCamera;
        if ((mFlags2 & Flag2_DebugCameraInfo) != 0)
            camera = &mDebugInfo->mCamera;

        sead::Vector3f pos;
        sead::Vector3f at;
        sead::Vector3f up;
        camera->getWorldPosByMatrix(&pos);
        camera->getUpVectorByMatrix(&up);

        if (sead::IsDerivedFrom<sead::LookAtCamera>(camera)) {
            at = static_cast<const sead::LookAtCamera*>(camera)->getAt();
        } else {
            sead::Vector3f look;
            camera->getLookVectorByMatrix(&look);
            const f32 distance = mDebugInfo != nullptr ? mDebugInfo->mAtDistance : 0.0f;
            at = pos - look * distance;
        }

        mDebugInfo->mTexts[0].format(
            "Position  ( %f, %f, %f )\nAttention ( %f, %f, %f )\nUp Vector ( %f, %f, %f )", pos.x,
            pos.y, pos.z, at.x, at.y, at.z, up.x, up.y, up.z);
    }

    if ((flags & 2) != 0) {
        const sead::Projection* projection = getRenderProjection();
        if (sead::IsDerivedFrom<sead::PerspectiveProjection>(projection))
            mDebugInfo->mTexts[1].format("PespectiveProjection");
        else if (sead::IsDerivedFrom<sead::FrustumProjection>(projection))
            mDebugInfo->mTexts[1].format("FrustumProjection");
        else if (sead::IsDerivedFrom<sead::OrthoProjection>(projection))
            mDebugInfo->mTexts[1].format("OrthoProjection");
        else if (sead::IsDerivedFrom<sead::DirectProjection>(projection))
            mDebugInfo->mTexts[1].format("DirectProjection");
        else
            mDebugInfo->mTexts[1].format("Unknown\n");

        mDebugInfo->mTexts[1].append("\n");

        f32 near;
        f32 far;
        f32 aspect;
        f32 fovy;
        sead::Vector2f offset;
        detail::SeadUtil::getNearFarAspectFovy(*projection, &near, &far, &aspect, &fovy, &offset);

        sead::FormatFixedSafeString<1024> text("Near:%f Far:%f\nAspect:%f Fovy:%f Offset:%f %f",
                                               near, far, aspect, sead::Mathf::rad2deg(fovy),
                                               offset.x, offset.y);
        mDebugInfo->mTexts[1].append(text);
    }
}

// NON_MATCHING: the saved camera vectors get their stack slots in a different order, and the
// original spills the camera target to its slot while this build keeps it in registers (so the up
// vector is reloaded from the stack when it is normalised); the same camera values are copied
// into the debug camera.
void Layer::copyCurrentCameraToDebugCamera_() {
    if (mRenderCamera == nullptr)
        return;

    sead::Vector3f pos;
    sead::Vector3f up;
    mRenderCamera->getWorldPosByMatrix(&pos);
    mRenderCamera->getUpVectorByMatrix(&up);

    sead::Vector3f at;
    if (sead::IsDerivedFrom<sead::LookAtCamera>(mRenderCamera)) {
        at = static_cast<const sead::LookAtCamera*>(mRenderCamera)->getAt();
    } else {
        sead::Vector3f look;
        mRenderCamera->getLookVectorByMatrix(&look);
        const f32 distance = mDebugInfo != nullptr ? mDebugInfo->mAtDistance : 0.0f;
        at = pos - look * distance;
    }

    mFlags2 |= Flag2_DebugCameraOffset;

    if (mDebugInfo == nullptr)
        return;

    // The debug camera is set up in steps, and the original reloads and checks the debug
    // information pointer for the bound position, the camera position and the camera placement.
    mDebugInfo->mCameraOffset = sead::Vector3f::zero;

    if (mDebugInfo == nullptr)
        return;

    mDebugInfo->mCameraOffset = at;

    if (mDebugInfo == nullptr)
        return;

    mDebugInfo->mCameraBackup.setPos(pos);

    mDebugInfo->mCameraBackup.setAt(at);
    mDebugInfo->mCameraBackup.setUp(up);
    mDebugInfo->mCameraBackup.normalizeUp();
    mDebugInfo->mCameraBackup.updateViewMatrix();
    mDebugInfo->mCamera = mDebugInfo->mCameraBackup;
}

void Layer::setBoundDebugCameraAt(const sead::Vector3f& pos) {
    if (mDebugInfo != nullptr)
        mDebugInfo->mCameraOffset = pos;
}

void Layer::setDebugCameraTwist(f32 twist) {
    if (mDebugInfo != nullptr)
        mDebugInfo->mRotate = twist;
}

void Layer::copyCurrentProjectionToDebugProjection_() {
    if (mRenderProjection == nullptr)
        return;

    f32 near;
    f32 far;
    f32 aspect;
    f32 fovy;
    sead::Vector2f offset;
    detail::SeadUtil::getNearFarAspectFovy(*mRenderProjection, &near, &far, &aspect, &fovy,
                                           &offset);

    if (mDebugInfo == nullptr)
        return;

    mDebugInfo->mFovy = sead::Mathf::rad2deg(fovy);
    mDebugInfo->mNear = near;
    mDebugInfo->mFar = far;
    mDebugInfo->mOffset = offset;
    mDebugInfo->mAspect = aspect;
}

DrawMethod* Layer::pushBackDrawMethod(u32 render_step, DrawMethod* method) {
    return mRenderSteps[render_step].pushBack(method) ? method : nullptr;
}

DrawMethod* Layer::pushBackDrawMethod(DrawMethod* method) {
    bool pushed = false;
    const s32 num_render_steps = mRenderSteps.size();
    for (s32 i = 0; i != num_render_steps; ++i)
        pushed |= mRenderSteps[i].pushBack(method) && method != nullptr;

    return pushed ? method : nullptr;
}

s32 Layer::removeDrawMethodByObject(const void* object) {
    s32 num_removed = 0;
    for (RenderStep& render_step : mRenderSteps)
        num_removed += render_step.removeByObject(object);

    return num_removed;
}

sead::Camera* Layer::getRenderCamera() const {
    if ((mFlags2 & Flag2_HasDebugCamera) != 0 &&
        (mFlags2 & (Flag2_DebugCameraActive | Flag2_FollowRenderCamera)) != 0 &&
        mDebugInfo != nullptr)
        return &mDebugInfo->mCamera;

    return mRenderCamera != nullptr ? mRenderCamera : &sDefaultCamera;
}

sead::Projection* Layer::getRenderProjection() const {
    if ((mFlags3 & Flag3_DebugProjection) != 0 && mDebugInfo != nullptr)
        return mDebugInfo->mProjection;

    return mRenderProjection != nullptr ? mRenderProjection : &sDefaultProjection;
}

void Layer::setLastDisplayListSize(u64 size) const {
    if (mLastDisplayListSize < size)
        mLastDisplayListSize = static_cast<u32>(size);
}

void Layer::setEnable(bool enable) {
    if (isEnabled() == enable)
        return;

    mRenderer->lockLayerList_();

    mFlags = enable ? mFlags | Flag_Enabled : mFlags & ~Flag_Enabled;
    mFlags |= Flag_UpdateDisplay;

    mRenderer->unlockLayerList_();
}

void Layer::setVisible(bool visible) {
    if (isVisible() == visible)
        return;

    mRenderer->lockLayerList_();

    mFlags = visible ? mFlags | Flag_Visible : mFlags & ~Flag_Visible;

    mRenderer->unlockLayerList_();
}

void Layer::setDisplayType(s32 displayType) {
    if (static_cast<s8>(mDisplayType) == displayType)
        return;

    mRenderer->lockLayerList_();

    mDisplayType = static_cast<u8>(displayType);
    mFlags |= Flag_UpdateDisplay;

    mRenderer->unlockLayerList_();
}

void Layer::postCalcCommand_() {
    postCalcCommandImpl();
}

bool Layer::isRenderingEnabled() const {
    if (!isVisible() || !isEnabled())
        return false;

    if (isForceInvisible())
        return false;

    return (mFlags & Flag_DisableRender) == 0;
}

void Layer::clearColor_(const RenderInfo& info) const {
    if (isForceDisableClear())
        return;

    if (mRenderStep == 0)
        return;

    if (info.mFrameBuffer == nullptr)
        return;

    u32 clr_flag = 0;
    if ((mRenderStep & RenderStepFlag_ClearDepth) != 0)
        clr_flag |= sead::FrameBuffer::cDepth;
    if ((mRenderStep & RenderStepFlag_ClearColor) != 0)
        clr_flag |= sead::FrameBuffer::cColor;

    info.mFrameBuffer->fastClear(info.getDrawContext(), 0, clr_flag, mClearColor, mClearDepth, 0,
                                 *info.mViewport, true);
}

void Layer::drawRenderStep_(const RenderInfo& info) const {
    const RenderStep& render_step = mRenderSteps[info.getRenderStep()];
    if ((render_step.mFlags & RenderStep::Flag_Enabled) == 0)
        return;

    preDrawRenderStepImpl(info);

    const auto methods_end = render_step.mDrawMethods.constEnd();
    for (auto it = render_step.mDrawMethods.constBegin(); it != methods_end; ++it) {
        preDrawRenderStepMethodImpl(info, *it);
        if ((it->mFlags & DrawMethod::Flag_Enabled) != 0)
            it->getCallback().invoke(info);
        postDrawRenderStepMethodImpl(info, *it);
    }

    postDrawRenderStepImpl(info);
}

void Layer::drawDebugInfo_(const RenderInfo&) const {}

}  // namespace agl::lyr
