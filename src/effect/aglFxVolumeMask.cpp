#include "effect/aglFxVolumeMask.h"

#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

namespace agl::utl {

// The canonical instantiations live in aglParameter.cpp, where ParameterBase's accessors are
// visible and get inlined into the generated virtual functions (clone in particular). Suppress
// duplicate instantiations here so the linker does not pick this translation unit's version.
extern template class Parameter<bool>;
extern template class Parameter<f32>;
extern template class Parameter<s32>;
extern template class Parameter<sead::Color4f>;

}  // namespace agl::utl

namespace agl::fx {

// NON_MATCHING: the default color is materialized with immediate moves rather than being loaded
// from read-only constants; the same color is written.
VolumeMask::UnitParameter::UnitParameter() {
    mRenderMaskColor = sead::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
}

// NON_MATCHING: codegen only. The shadow state is zeroed with four copies of
// sead::Matrix44f::zero where the original merges the whole state into one zeroing block, and the
// inlined sead::Buffer element construction and the block ordering are scheduled differently; the
// same buffers, parameters and default values are set.
void VolumeMask::initialize(const InitializeArg& arg, sead::Heap* heap) {
    mViews.tryAllocBuffer(arg.mNumViews, heap, 8);

    mUnitParameters.tryAllocBuffer(arg.mNumLayers, heap, 8);
    mUnits.tryAllocBuffer(arg.mNumLayers, heap, 8);

    for (s32 i = 0; i < mViews.size(); ++i) {
        View& view = mViews[i];
        view.mMaskSamplers.tryAllocBuffer(arg.mNumLayers, heap, 8);
        view.mMaskTextures.tryAllocBuffer(arg.mNumLayers, heap, 8);
        view.mLayerSamplers.tryAllocBuffer(arg.mNumLayers, heap, 8);
        view.mLayerTextures.tryAllocBuffer(arg.mNumLayers, heap, 8);

        for (s32 j = 0; j < arg.mNumLayers; ++j) {
            view.mMaskTextures[j] = nullptr;
            view.mLayerTextures[j] = nullptr;
        }
    }

    mEnable.init(true, "enable", "有効", &mCommonParamObj);
    mShadowmapReduceLevelParam.init(2, "shadowmap_reduce_level",
                                    "参照時のシャドウマップの幅（元画像に対する分割数）",
                                    "Min = 0, Max = 8, Mode = MinMaxLock", &mCommonParamObj);
    mIsDepthConvolveMaxParam.init(false, "depth_convolve_max", "Max を使って縮小デプスを作成する",
                                  &mCommonParamObj);
    mIsShadowConvolveMaxParam.init(true, "shadow_convolve_max",
                                   "Max を使って縮小シャドウマップを作成する", &mCommonParamObj);
    mParameterList.addObj(&mCommonParamObj, "common");

    for (s32 i = 0; i < mUnitParameters.size(); ++i) {
        UnitParameter& unit = mUnitParameters[i];
        unit.mEnable.init(true, "enable", "有効", &unit);
        unit.mAutoAdjustNear.init(false, "autoAdjustNear", "Near 平面をカメラから取得する", &unit);
        unit.mLayerReduceLevel.init(3, "layer_reduce_level", "レイヤーの幅（元画像に対する分割数）",
                                    "Min = 0, Max = 8, Mode = MinMaxLock", &unit);
        unit.mLayerNumber.init(0x100, "layer_number", "レイヤーの枚数", "Min = 0, Max =  256",
                               &unit);
        unit.mLayerDistNonlinear.init(1.0f, "layer_dist_nonlinear", "レイヤーの距離にかかる乗数",
                                      "Min = 0, Max = 4", &unit);
        unit.mShadowmapAmpLow.init(-1.0f, "shadowmap_amp_low", "マッピング範囲（暗）",
                                   "Min = -8, Max = 8", &unit);
        unit.mShadowmapAmpHigh.init(1.0f, "shadowmap_amp_high", "マッピング範囲（明）",
                                    "Min = -8, Max = 8", &unit);
        unit.mShadowmapPcfType.init(0, "shadowmap_pcf_type", "シャドウマップ参照時の PCF 処理",
                                    &unit);
        unit.mRangeNear.init(1.0f, "range_near", "範囲（近）", "Min = 0, Max = 100", &unit);
        unit.mRangeFar.init(25.0f, "range_far", "範囲（遠）", "Min = 1, Max = 10000", &unit);
        unit.mGaussianKernel.init(3, "gaussian_kernel", "ガウシアンのカーネルサイズ", &unit);
        unit.mRenderMaskColor.init(sead::Color4f(1.0f, 0.788f, 0.46f, 1.0f), "render_mask_color",
                                   "マスク画像レンダリング時の色", &unit);

        sead::FormatFixedSafeString<32> name("unit_%d", i);
        mParameterList.addObj(&unit, name);
    }

    mCommonConfig.mShadowmapReduceLevel = mShadowmapReduceLevelParam.ref();
    mCommonConfig.mIsDepthConvolveMax = mIsDepthConvolveMaxParam.ref();
    mCommonConfig.mIsShadowConvolveMax = mIsShadowConvolveMaxParam.ref();

    for (s32 i = 0; i < mUnitParameters.size(); ++i) {
        UnitParameter& param = mUnitParameters[i];
        Unit& unit = mUnits[i];

        unit.mEnable = param.mEnable.ref();
        unit.mAutoAdjustNear = param.mAutoAdjustNear.ref();
        unit.mLayerReduceLevel =
            static_cast<u8>(sead::Mathi::min(param.mLayerReduceLevel.ref(), 5));
        unit.mLayerNumber = static_cast<u16>(param.mLayerNumber.ref());
        unit.mLayerDistNonlinear = param.mLayerDistNonlinear.ref();
        unit.mShadowmapAmpLow = param.mShadowmapAmpLow.ref();
        unit.mShadowmapAmpHigh = param.mShadowmapAmpHigh.ref();
        unit.mShadowmapPcfType = static_cast<u8>(param.mShadowmapPcfType.ref());
        unit.mRangeNear = param.mRangeNear.ref();
        unit.mRangeFar = param.mRangeFar.ref();
        unit.mGaussianKernel = static_cast<u8>(param.mGaussianKernel.ref());
        unit.mRenderMaskColor = param.mRenderMaskColor.ref();

        if (sead::Mathf::abs(unit.mLayerDistNonlinear - 1.0f) < 0.01f)
            unit.mLayerDistNonlinear = 1.0f;
    }

    mDebugTexturePage.setUp(arg.mNumViews, sead::SafeString("VolumeMask"), heap);
}

}  // namespace agl::fx
