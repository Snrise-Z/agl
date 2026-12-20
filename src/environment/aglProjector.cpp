#include "environment/aglProjector.h"

#include <gfx/seadProjection.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "utility/aglDevTools.h"

namespace agl::env {

Projector::Projector(ProjectionType type)
    : mProjType(type, "proj_type", "proj", this),
      mViewPos(sead::Vector3f(0.0f, 1000.0f, 0.0f), "view_pos", "視点位置", this),
      mViewAt(sead::Vector3f(0.0f, 0.0f, 0.1f), "view_at", "注視点", this),
      mViewUp(sead::Vector3f(0.0f, 0.0f, 1.0f), "view_up", "上方向", this),
      mNear(1.0f, "near", "ニア", this), mFar(10000.0f, "far", "ファー", this),
      mAspect(1.0f, "aspect", "アスペクト", this), mFovy(45.0f, "fovy", "画角（度）", this),
      mHeight(1000.0f, "height", "高さ", this) {
    // The view, projection and combined matrices start out as the identity. They are written out
    // because sead::Matrix44f::makeIdentity() does not compile against this sead (seadMatrix.hpp
    // forwards to Matrix44CalcCommon::makeIdentity() without the matrix to fill in), and these
    // explicit forms also give the constant stores the original emits.
    mViewMtx =
        sead::Matrix34f(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    mProjMtx = sead::Matrix44f(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
                               0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    mViewProjMtx = sead::Matrix44f(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
                                   0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
}

Projector::~Projector() = default;

// NON_MATCHING: the rows of mProjMtx * mViewMtx are multiplied one after another while the
// original multiplies all four of them before storing; the instructions, the lanes and the
// fields accessed are the same, only the order and the register allocation differ.
void Projector::update() {
    updateViewMatrix();
    updateProjectionMatrix();
    mViewProjMtx.setMul(mProjMtx, mViewMtx);
}

void Projector::drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                          const sead::Matrix44f& mtx2, s32) const {
    utl::DevTools::drawCamera(context, mViewMtx, mViewAt.ref(), mtx, mtx2, true,
                              sead::Color4f::cWhite, 1.0f);

    if (mProjType.ref() == cProjectionType_Perspective) {
        sead::PerspectiveProjection projection(mNear.ref(), mFar.ref(),
                                               sead::Mathf::deg2rad(mFovy.ref()), mAspect.ref());
        utl::DevTools::drawFrustum(context, mViewMtx, projection, mtx, mtx2, true,
                                   sead::Color4f::cWhite);
    } else if (mProjType.ref() == cProjectionType_Ortho) {
        sead::Viewport viewport(0.0f, 0.0f, mAspect.ref() * mHeight.ref(), mHeight.ref());
        sead::OrthoProjection projection(mNear.ref(), mFar.ref(), viewport);
        utl::DevTools::drawFrustum(context, mViewMtx, projection, mtx, mtx2, true,
                                   sead::Color4f::cWhite);
    }
}

// Builds the camera view matrix of mViewPos looking at mViewAt.
// NON_MATCHING: the same instructions, branch structure and field accesses as the original, but
// the components of the view axis are kept in different registers and the last block stores the
// view matrix in a different order; the twelve stored elements are computed from the same values.
void Projector::updateViewMatrix() {
    const sead::Vector3f& view_pos = mViewPos.ref();

    // The view axis points from the target back towards the eye position.
    sead::Vector3f dir = view_pos - mViewAt.ref();
    if (dir.normalize() < sead::Mathf::epsilon())
        dir = sead::Vector3f::ey;

    // The up vector must neither be zero nor parallel to the view axis; a degenerate one is
    // replaced by the cross product of the view axis with the x axis and, if that is degenerate as
    // well, with the z axis.
    sead::Vector3f up = mViewUp.ref();
    const f32 up_len = up.normalize();
    if (up_len < sead::Mathf::epsilon() ||
        sead::Mathf::abs(dir.dot(up)) > 1.0f - sead::Mathf::epsilon())
        up = dir.cross(sead::Vector3f::ex);
    if (up_len < sead::Mathf::epsilon() ||
        sead::Mathf::abs(dir.dot(up)) > 1.0f - sead::Mathf::epsilon())
        up = dir.cross(sead::Vector3f::ez);

    sead::Vector3f x = up.cross(dir);
    x.normalize();
    const sead::Vector3f y = dir.cross(x);

    mViewMtx.m[0][0] = x.x;
    mViewMtx.m[0][1] = x.y;
    mViewMtx.m[0][2] = x.z;
    mViewMtx.m[0][3] = -x.dot(view_pos);
    mViewMtx.m[1][0] = y.x;
    mViewMtx.m[1][1] = y.y;
    mViewMtx.m[1][2] = y.z;
    mViewMtx.m[1][3] = -y.dot(view_pos);
    mViewMtx.m[2][0] = dir.x;
    mViewMtx.m[2][1] = dir.y;
    mViewMtx.m[2][2] = dir.z;
    mViewMtx.m[2][3] = -dir.dot(view_pos);
}

void Projector::updateProjectionMatrix() {
    if (mProjType.ref() == cProjectionType_Perspective) {
        sead::PerspectiveProjection projection(mNear.ref(), mFar.ref(),
                                               sead::Mathf::deg2rad(mFovy.ref()), mAspect.ref());
        mProjMtx = projection.getProjectionMatrix();
    } else if (mProjType.ref() == cProjectionType_Ortho) {
        sead::Viewport viewport(0.0f, 0.0f, mAspect.ref() * mHeight.ref(), mHeight.ref());
        sead::OrthoProjection projection(mNear.ref(), mFar.ref(), viewport);
        mProjMtx = projection.getProjectionMatrix();
    }
}

s32 Projector::getTypeID() const {
    return sTypeInfo->id;
}

const TypeInfo* Projector::sTypeInfo = nullptr;

template EnvObj* EnvObj::TypeToID<Projector>::createInstance(sead::Heap*);

}  // namespace agl::env
