#pragma once

#include "utility/aglMultiFilterUnit.h"

namespace agl::utl {

class ExpandFilter : public MultiFilterUnit {
public:
    ExpandFilter(int index)
        : MultiFilterUnit(FilterType::cFilterType_Expand, index),
          mOffsetAdjust(0.0f, "offset_adjust", "フェッチ位置調整", &mParamObj),
          mReduceScale(2, "reduce_scale", "拡大スケール", &mParamObj) {}
    ~ExpandFilter() override;

    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doCalcResultInfo_(MultiFilterResultInfo* result_info) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;

    void drawExpand_(agl::DrawContext* draw_context, MultiFilterDrawContext* context,
                     FilterScale scale) const;

private:
    Parameter<f32> mOffsetAdjust;  // 0x118
    Parameter<s32> mReduceScale;   // 0x138
};

KSYS_CHECK_SIZE_NX150(ExpandFilter, 0x158);

}  // namespace agl::utl
