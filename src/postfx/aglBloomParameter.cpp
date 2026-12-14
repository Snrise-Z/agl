#include "postfx/aglBloomParameter.h"

#include "utility/aglDevTools.h"
#include "utility/aglParameterObj.h"

namespace agl::utl {

// These instantiations already exist in aglParameter.cpp, where ParameterBase's accessors are
// visible and can be inlined into the generated virtual functions (clone in particular).
// Suppress duplicate instantiations here so that the linker does not pick this translation unit's
// version.
extern template class Parameter<bool>;
extern template class Parameter<f32>;
extern template class Parameter<s32>;
extern template class Parameter<sead::Color4f>;

}  // namespace agl::utl

namespace agl::pfx {

namespace {

const s32 cGatherNum = 2;
const s32 cDepthNum = 3;

const char* const cGatherNames[cGatherNum] = {"", "shaft_"};

const char* const cDepthNames[cDepthNum] = {"depth_gain", "depth_offset", "shaft_d"};

const char* const cDepthValueLabels[cDepthNum] = {"終了スケール", "オフセット", "終了スケール"};

const char* const cDepthValueStartLabels[cDepthNum] = {"開始スケール", "開始オフセット",
                                                       "開始スケール"};

}  // namespace

BloomParameter::BloomParameter() {}

// NON_MATCHING: only register allocation and loop strength reduction differ. The compiler turns
// the gather/depth index loops into running-pointer loops and spills the parameter object while the
// colors are set up; the same parameters are registered with the same names, labels and values.
void BloomParameter::initialize(utl::IParameterObj* param_obj, sead::Heap* heap) {
    mEditType.init(0, "edit_type", "編集方法", param_obj);
    mAspect.init(1.0f, "aspect", "アスペクト", param_obj);
    mThreshholdBalance.init(sead::Color4f::cWhite, "threshhold_balance", "抽出バランス", param_obj);
    mFinalBlend.init(2, "finalblend", "ブレンド", param_obj);
    mIsEnableDepthClamp.init(false, "enable_depth_clamp", "効果を0-1でクランプ", param_obj);
    mIsEnableLuminanceOffset.init(false, "enable_luminance_offset", "輝度オフセット有効",
                                  param_obj);
    mIsEnableClampedLuminance.init(false, "enable_clamped_luminance", "輝度クランプ有効",
                                   param_obj);
    mLuminanceIntensity.init(1.0f, "luminance_intensity", "輝度オフセットスケール", param_obj);
    mClampedLuminance.init(10.0f, "clamped_luminance", "輝度クランプ値", param_obj);
    mExType.init(0, "ex_type", "追加効果", param_obj);
    mExIteration.init(5, "ex_iteration", "繰り返し", param_obj);

    for (s32 i = 0; i < cGatherNum; ++i) {
        mGather[i].mThreshhold.init(
            0.75f, sead::FormatFixedSafeString<128>("%sthreshhold", cGatherNames[i]), "閾値",
            param_obj);
        mGather[i].mThresholdRange.init(
            0.1f, sead::FormatFixedSafeString<128>("%sthreshold_range", cGatherNames[i]),
            "閾値境界なめらか", param_obj);
        mGather[i].mIntensity.init(1.0f,
                                   sead::FormatFixedSafeString<128>("%sintensity", cGatherNames[i]),
                                   "インテンシティ", param_obj);
        mGather[i].mFinalGather.init(
            sead::Color4f::cWhite,
            sead::FormatFixedSafeString<128>("%sfinalgather", cGatherNames[i]), "カラー",
            param_obj);
        mGather[i].mExpand.init(1.0f, sead::FormatFixedSafeString<128>("%sexpand", cGatherNames[i]),
                                "拡散(1.0が標準)", param_obj);
    }

    mColor1.init(sead::Color4f::cWhite, sead::FormatFixedSafeString<128>("color%d", 1), "合成色",
                 param_obj);
    mColor2.init(sead::Color4f::cWhite, sead::FormatFixedSafeString<128>("color%d", 2), "合成色",
                 param_obj);
    mColor3.init(sead::Color4f::cWhite, sead::FormatFixedSafeString<128>("color%d", 3), "合成色",
                 param_obj);
    mColor4.init(sead::Color4f(1.0f, 1.0f, 1.0f, 0.0f),
                 sead::FormatFixedSafeString<128>("color%d", 4), "合成色", param_obj);

    for (s32 i = 0; i < cDepthNum; ++i) {
        mDepth[i].mIsEnable.init(false,
                                 sead::FormatFixedSafeString<128>("enable_%s", cDepthNames[i]),
                                 "有効", param_obj);
        mDepth[i].mStart.init(utl::DevTools::calcScale(0.0f),
                              sead::FormatFixedSafeString<128>("%s_start", cDepthNames[i]), "開始",
                              param_obj);
        mDepth[i].mEnd.init(utl::DevTools::calcScale(100.0f),
                            sead::FormatFixedSafeString<128>("%s_end", cDepthNames[i]), "終了",
                            param_obj);
        mDepth[i].mValue.init(1.0f, sead::FormatFixedSafeString<128>("%s_value", cDepthNames[i]),
                              cDepthValueLabels[i], param_obj);
        mDepth[i].mValueStart.init(
            1.0f, sead::FormatFixedSafeString<128>("%s_value_start", cDepthNames[i]),
            cDepthValueStartLabels[i], param_obj);
    }

    if (mLuminanceType == 1) {
        mLuminanceWeights[0] = mThreshholdBalance.ref().r;
        mLuminanceWeights[1] = mThreshholdBalance.ref().g;
        mLuminanceWeights[2] = mThreshholdBalance.ref().b;
    } else {
        mLuminanceWeights[0] = 0.298912f;
        mLuminanceWeights[1] = 0.586611f;
        mLuminanceWeights[2] = 0.114478f;
    }

    const f32 total = mLuminanceWeights[0] + mLuminanceWeights[1] + mLuminanceWeights[2];
    if (total > 0.0f) {
        const f32 inv = 1.0f / total;
        mLuminanceWeights[0] *= inv;
        mLuminanceWeights[1] *= inv;
        mLuminanceWeights[2] *= inv;
    }
}

}  // namespace agl::pfx
