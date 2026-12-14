#include "utility/aglMultiFilterUnit.h"

#include <basis/seadNew.h>
#include <hostio/seadHostIOEventListener.h>
#include "utility/aglBlurFilter.h"
#include "utility/aglChangeFormat.h"
#include "utility/aglColorCorrectionFilter.h"
#include "utility/aglColorDrift.h"
#include "utility/aglExpandFilter.h"
#include "utility/aglMultiFilter.h"
#include "utility/aglReduceFilter.h"
#include "utility/aglTrimming.h"

namespace agl::utl {

sead::SafeString MultiFilterUnit::getFilterName(FilterType type) {
    sead::SafeString filter_name[] = {
        "reduce", "expand", "blur", "color_correction", "change_format", "color_drift", "trimming",
    };
    return filter_name[static_cast<u32>(type)];
}

MultiFilterUnit::MultiFilterUnit(FilterType type, int index)
    : sead::TListNode<MultiFilterUnit*>(this), mFilterType(type),
      mFilterId((static_cast<u32>(type) << 8) + 0x100 | (index + 1)),
      mEnable(false, "enable", "有効", &mParamObj), mActive(false, "active", "active", &mParamObj),
      mSaveIndex(-1, "save_index", "save_index", &mParamObj) {
    addObj(&mParamObj, "param_array");
}

MultiFilterUnit::~MultiFilterUnit() {}

MultiFilterUnit* MultiFilterUnit::create(FilterType type, int index, sead::Heap* heap) {
    switch (type) {
    case FilterType::cFilterType_Reduce:
        return new (heap) ReduceFilter(index);
    case FilterType::cFilterType_Expand:
        return new (heap) ExpandFilter(index);
    case FilterType::cFilterType_Blur:
        return new (heap) BlurFilter(index);
    case FilterType::cFilterType_ColorCorrection:
        return new (heap) ColorCorrectionFilter(index);
    case FilterType::cFilterType_ChangeFormat:
        return new (heap) ChangeFormat(index);
    case FilterType::cFilterType_ColorDrift:
        return new (heap) ColorDrift(index);
    case FilterType::cFilterType_Trimming:
        return new (heap) Trimming(index);
    default:
        return nullptr;
    }
}

void MultiFilterUnit::initialize(MultiFilter* filter, sead::TList<MultiFilterUnit*>* list,
                                 sead::Heap* heap) {
    mMultiFilter = filter;
    mpInactiveList = list;
    list->pushBack(this);
    doInitialize_(heap);
}

void MultiFilterUnit::destroy() {
    inactivate();
    doDestroy_();
    delete this;
}

void MultiFilterUnit::inactivate() {
    mpInactiveList->pushFront(this);
    mActive = false;
    doResetParameters_();
}

void MultiFilterUnit::activate() {
    mMultiFilter->mActiveFilterList.pushBack(this);
    mEnable = true;
    mActive = true;
}

BlurFilter::BlurFilter(int index)
    : MultiFilterUnit(FilterType::cFilterType_Blur, index),
      mBlurType(4, "blur_type", "ブラータイプ", &mParamObj),
      mBlurNum(1, "blur_num", "ブラー反復回数", &mParamObj),
      mGaussianKernel(9, "gaussian_kernel", "ガウシアンカーネル", &mParamObj) {}

ChangeFormat::ChangeFormat(int index)
    : MultiFilterUnit(FilterType::cFilterType_ChangeFormat, index),
      mFormat(4, "format", "フォーマット", &mParamObj), mCompSelR(0, "comp_sel_r", "R", &mParamObj),
      mCompSelG(1, "comp_sel_g", "G", &mParamObj), mCompSelB(2, "comp_sel_b", "B", &mParamObj),
      mCompSelA(5, "comp_sel_a", "A", &mParamObj) {}

ColorDrift::ColorDrift(int index)
    : MultiFilterUnit(FilterType::cFilterType_ColorDrift, index),
      mDriftR(sead::Vector2f::zero, "drift_r", "ずれR", &mParamObj),
      mDriftG(sead::Vector2f::zero, "drift_g", "ずれG", &mParamObj),
      mDriftB(sead::Vector2f::zero, "drift_b", "ずれB", &mParamObj) {}

Trimming::Trimming(int index)
    : MultiFilterUnit(FilterType::cFilterType_Trimming, index),
      mTrimCenter(sead::Vector2f::zero, "trim_center", "中心位置", &mParamObj),
      mTrimScale(sead::Vector2f(0.5f, 0.5f), "trim_scale", "スケール", &mParamObj) {}

}  // namespace agl::utl
