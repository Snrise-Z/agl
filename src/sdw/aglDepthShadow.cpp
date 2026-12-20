#include "KingSystem/Graphics/aglDepthShadow.h"

#include <heap/seadHeap.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglDrawContext.h"

namespace agl::sdw {

namespace {

/// The near depth the cascade chain starts at.
constexpr f32 cFirstCascadeNear = 10.0f;
/// The depth range of every cascade after the first one.
constexpr f32 cCascadeRange = 500.0f;
/// The far depth the cascade chain always spans at least.
constexpr f32 cMinCascadeFar = 20000.0f;

}  // namespace

KSYS_CHECK_SIZE_NX150(DepthShadowUnit, 0x5d8);

using BitFlag = sead::BitFlag<u32>;
using BoundBox = sead::BoundBox3f;
using Sphere = sead::Sphere<sead::Vector3f>;

// NON_MATCHING: the stack slots of the string temporaries and the register allocation differ; the
// same parameters are constructed with the same names, labels, metas, values and order.
DepthShadow::DepthShadow()
    : utl::IParameterIO("aglsdw", 0),
      mpCheckBoundingBox(&DepthShadow::checkAndUpdateLightSpaceDirectional_<BoundBox>),
      mpCheckBoundingSphere(&DepthShadow::checkAndUpdateLightSpaceDirectional_<Sphere>),
      mCascadeNum(1, "cascade_num", "Cascade Num", "", &mParamObj),
      mMipLevelNum(1, "mip_level_num", "MipLevel Num", "Min=1, Max=8", &mParamObj),
      mDepthClamp(true, "depth_clamp", "Depth Clamp", "", &mParamObj),
      mBoundingCalcType(1, "bounding_calc_type", "Bounding Calc Type", "", &mParamObj),
      mOptimizeOffsetNear(0.0f, "optimize_offset_near", "Optimize Offset Near", "Min=0",
                          &mParamObj),
      mOptimizeOffsetFar(0.0f, "optimize_offset_far", "Optimize Offset Far", "Min=0", &mParamObj),
      mStableTexelWidth(1, "stable_texel_width", "Stable Texel Width", "Min=1, Max=32", &mParamObj),
      mCascadeNear(nullptr, "cascade_near", "cascade_near", "", &mParamObj),
      mSamePointEpsilon(0.05f, "same_point_epsilon", "Same Point Epsilon", "Min=0, Max=1",
                        &mParamObj),
      mNearFarMarginArray(nullptr, "near_far_margin_array", "Near Far Margin", "", &mParamObj),
      mIsDirectional(true), mpCallback(nullptr), mDebugCascadeMask(0) {}

DepthShadow::~DepthShadow() {
    mShadowMap.free();
    mUnits.freeBuffer();
}

// NON_MATCHING: the original reloads the cascade near buffer pointer in both branches of the depth
// loop while our build hoists the load out of the branch, and the constant loads are scheduled
// differently. Every allocation, call, loop bound and stored value is identical.
void DepthShadow::initialize(const CreateArg& arg, sead::Heap* heap) {
    mCascadeNum = arg.mCascadeNum;

    mUnits.tryAllocBuffer(arg.mCascadeNum, heap);
    mCascadeNear.allocateBuffer(heap, arg.mCascadeNum + 1);
    mNearFarMarginArray.allocateBuffer(heap, arg.mCascadeNum);

    for (s32 i = 0; i < arg.mCascadeNum; i++) {
        mCascadeNear.ref()[i] =
            (i == 0) ? cFirstCascadeNear : mCascadeNear.ref()[i - 1] + cCascadeRange;
        getUnit(i).initialize(heap);
        mNearFarMarginArray.ref()[i] = 0.0f;
    }
    mCascadeNear.ref()[arg.mCascadeNum] = sead::Mathf::clampMin(
        mCascadeNear.ref()[arg.mCascadeNum - 1] + cCascadeRange, cMinCascadeFar);

    ShadowMap::CreateArg shadow_map_arg;
    shadow_map_arg.mCascadeNum = arg.mCascadeNum;
    mShadowMap.initialize(shadow_map_arg, heap);

    addObj(&mParamObj, "depth_shadow");

    for (s32 i = 0; i < arg.mCascadeNum; i++) {
        addObj(&getUnit(i), sead::FormatFixedSafeString<32>("shadow_unit_%d", i));
    }

    addObj(&mShadowMap, "shadow_map");
}

void DepthShadow::freeShadowMap(bool free_full) const {
    if (free_full)
        mShadowMap.free();
    else
        mShadowMap.freeFullOnly();
}

// NON_MATCHING: the cascade count and the adjustment of the receiver to the shadow map are
// scheduled in a different order; the values passed are identical.
void DepthShadow::allocShadowMap(agl::DrawContext* draw_context) const {
    mShadowMap.allocDepthBuffer(
        draw_context, sead::Mathi::min(sead::Mathi::max(mCascadeNum.ref(), 1), mUnits.size()),
        mMipLevelNum.ref());
}

// NON_MATCHING: the register allocation and the instruction scheduling differ (the address of the
// shadow map is computed at a different point of the loop preheader); the same calls run in the
// same order with the same arguments.
void DepthShadow::drawShadowMap(agl::DrawContext* draw_context) const {
    const s32 cascade_num = sead::Mathi::min(sead::Mathi::max(mCascadeNum.ref(), 1), mUnits.size());

    CallbackArg arg = {0, this, draw_context};

    for (s32 i = 0; i < cascade_num; i++) {
        const DepthShadowUnit& unit = getUnit(i);
        mShadowMap.beginDepthBuffer(draw_context, i, unit.mShadowMapOffset, unit.mShadowMapSize);

        arg.mCascadeIndex = i;
        if (mpCallback != nullptr)
            mpCallback->invoke(arg);

        mShadowMap.endDepthBuffer(draw_context, i);
    }

    if (mShadowMap.mType.ref() == 1)
        mShadowMap.drawVariance(draw_context);
}

void DepthShadow::copyReducedShadowMap(agl::DrawContext* draw_context) const {
    mShadowMap.drawReduce(draw_context);
}

void DepthShadow::updatePlaneClipInfo() {
    for (s32 i = 0; i < mCascadeNum.ref(); i++)
        getUnit(i).updatePlaneClipInfo();
}

void DepthShadow::updateSceneMatrix(const sead::Matrix34f& cam_view,
                                    const sead::Matrix44f& cam_proj) {
    const s32 cascade_num = sead::Mathi::min(sead::Mathi::max(mCascadeNum.ref(), 1), mUnits.size());
    mCascadeNum = cascade_num;

    for (s32 i = 0; i < cascade_num; i++) {
        DepthShadowUnit& unit = getUnit(i);

        // The margin only moves the outer depths of the cascade chain; the depth two cascades
        // share must stay where it is.
        f32 depth_near = mCascadeNear.ref()[i];
        depth_near -= (i != 0) ? mNearFarMarginArray.ref()[i] : 0.0f;

        f32 depth_far = mCascadeNear.ref()[i + 1];
        depth_far += (i != cascade_num - 1) ? mNearFarMarginArray.ref()[i] : 0.0f;
        unit.updateSceneMatrix(mLightMatrix, cam_view, cam_proj, depth_near, depth_far,
                               mSamePointEpsilon.ref());
    }

    switch (mBoundingCalcType.ref()) {
    case 0:
        mpCheckBoundingBox = &DepthShadow::checkAndUpdateWorld_;
        mpCheckBoundingSphere = &DepthShadow::checkAndUpdateWorld_;
        break;
    case 1:
        if (mIsDirectional) {
            mpCheckBoundingBox = &DepthShadow::checkAndUpdateLightSpaceDirectional_<BoundBox>;
            mpCheckBoundingSphere = &DepthShadow::checkAndUpdateLightSpaceDirectional_<Sphere>;
        } else {
            mpCheckBoundingBox = &DepthShadow::checkAndUpdateLightSpace_<BoundBox>;
            mpCheckBoundingSphere = &DepthShadow::checkAndUpdateLightSpace_<Sphere>;
        }
        break;
    case 2:
        mpCheckBoundingBox = &DepthShadow::checkOnly_<BoundBox>;
        mpCheckBoundingSphere = &DepthShadow::checkOnly_<Sphere>;
        break;
    default:
        mpCheckBoundingBox = &DepthShadow::noCheck_<BoundBox>;
        mpCheckBoundingSphere = &DepthShadow::noCheck_<Sphere>;
        break;
    }
}

void DepthShadow::clipByPlane(const sead::Plane3f& plane) {
    for (s32 i = 0; i < mCascadeNum.ref(); i++)
        getUnit(i).clipByPlane(plane);
}

void DepthShadow::updateShadowMatrix() {
    for (s32 i = 0; i < mCascadeNum.ref(); i++) {
        const f32 offset_near = (i == 0) ? mOptimizeOffsetNear.ref() : 0.0f;
        const f32 offset_far = (i == mCascadeNum.ref() - 1) ? mOptimizeOffsetFar.ref() : 0.0f;
        getUnit(i).updateShadowMatrix(mShadowMap.mSizeW.ref() / mStableTexelWidth.ref(),
                                      mShadowMap.mSizeH.ref() / mStableTexelWidth.ref(),
                                      offset_near, offset_far);
    }
}

BitFlag DepthShadow::checkAndUpdateWorld_(const sead::BoundBox3f& bounding, int cascadeIdx,
                                          BitFlag flag) {
    BitFlag result;
    for (s32 i = 0; i < mCascadeNum.ref(); i++) {
        if (flag.isOnBit(i))
            continue;

        DepthShadowUnit& unit = getUnit(i);
        if (!unit.isInsideClipPlanes_(bounding))
            continue;

        sead::BoundBox3f& bound = unit.mWorldBounding[cascadeIdx];
        if (bound.mMin.x > bounding.mMin.x)
            bound.mMin.x = bounding.mMin.x;
        if (bound.mMin.y > bounding.mMin.y)
            bound.mMin.y = bounding.mMin.y;
        if (bound.mMin.z > bounding.mMin.z)
            bound.mMin.z = bounding.mMin.z;
        if (bound.mMax.x < bounding.mMax.x)
            bound.mMax.x = bounding.mMax.x;
        if (bound.mMax.y < bounding.mMax.y)
            bound.mMax.y = bounding.mMax.y;
        if (bound.mMax.z < bounding.mMax.z)
            bound.mMax.z = bounding.mMax.z;

        result.setBit(i);
    }

    return result;
}

// NON_MATCHING: the register allocation differs; the original reloads the cascade unit address
// after the sphere conversion. The logic is identical.
BitFlag DepthShadow::checkAndUpdateWorld_(const sead::Sphere<sead::Vector3f>& bounding,
                                          int cascadeIdx, BitFlag flag) {
    sead::BoundBox3f converted;
    bool hasConverted = false;
    BitFlag result;

    for (s32 i = 0; i < mCascadeNum.ref(); i++) {
        if (flag.isOnBit(i))
            continue;

        DepthShadowUnit& unit = getUnit(i);
        if (bounding.getRadius() <= 0.0f)
            continue;

        if (!unit.isInsideClipPlanes_(bounding))
            continue;

        if (!hasConverted) {
            unit.convBoundingSphereToBox(&converted, bounding);
            hasConverted = true;
        }

        sead::BoundBox3f& bound = unit.mWorldBounding[cascadeIdx];
        if (bound.mMin.x > converted.mMin.x)
            bound.mMin.x = converted.mMin.x;
        if (bound.mMin.y > converted.mMin.y)
            bound.mMin.y = converted.mMin.y;
        if (bound.mMin.z > converted.mMin.z)
            bound.mMin.z = converted.mMin.z;
        if (bound.mMax.x < converted.mMax.x)
            bound.mMax.x = converted.mMax.x;
        if (bound.mMax.y < converted.mMax.y)
            bound.mMax.y = converted.mMax.y;
        if (bound.mMax.z < converted.mMax.z)
            bound.mMax.z = converted.mMax.z;

        result.setBit(i);
    }

    return result;
}

// NON_MATCHING: the original computes the cascade unit address before the debug enable mask test,
// while our build computes the mask first; the register allocation differs as well. The logic is
// identical.
void DepthShadow::drawDebug(agl::DrawContext* draw_context, const sead::Matrix34f& cam_view,
                            const sead::Matrix44f& cam_proj) const {
    if (mDebugCascadeMask == 0)
        return;

    // Bit i of the mask enables the debug geometry of cascade i and bit i + the cascade count the
    // debug drawing of its shadow map.
    const s32 cascade_num = mCascadeNum.ref();
    for (s32 i = 0; i < cascade_num; i++) {
        getUnit(i).mDebugEnable = (mDebugCascadeMask & (1u << i)) != 0;
        if ((mDebugCascadeMask & (1u << i)) != 0)
            getUnit(i).drawDebug(draw_context, mLightMatrix, cam_view, cam_proj);

        if ((mDebugCascadeMask & (1u << (i + mUnits.size()))) != 0)
            mShadowMap.drawDebug(draw_context, i, getUnit(i).mShadowProjMatrix, cam_view, cam_proj);
    }
}

template BitFlag DepthShadow::checkAndUpdateLightSpaceDirectional_(const BoundBox&, int, BitFlag);
template BitFlag DepthShadow::checkAndUpdateLightSpaceDirectional_(const Sphere&, int, BitFlag);
template BitFlag DepthShadow::checkAndUpdateLightSpace_(const BoundBox&, int, BitFlag);
template BitFlag DepthShadow::checkAndUpdateLightSpace_(const Sphere&, int, BitFlag);
template BitFlag DepthShadow::checkOnly_(const BoundBox&, int, BitFlag);
template BitFlag DepthShadow::checkOnly_(const Sphere&, int, BitFlag);
template BitFlag DepthShadow::noCheck_(const BoundBox&, int, BitFlag);
template BitFlag DepthShadow::noCheck_(const Sphere&, int, BitFlag);

template bool DepthShadowUnit::isInsideClipPlanes_(const BoundBox&) const;
template bool DepthShadowUnit::isInsideClipPlanes_(const Sphere&) const;

}  // namespace agl::sdw
