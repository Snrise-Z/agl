#pragma once

#include "utility/aglMultiFilterUnit.h"

namespace agl::utl {

class ReduceFilter : public MultiFilterUnit {
public:
    ReduceFilter(int index)
        : MultiFilterUnit(FilterType::cFilterType_Reduce, index),
          mOffsetAdjust(0.0f, "offset_adjust", "フェッチ位置調整", &mParamObj),
          mReduceScale(2, "reduce_scale", "縮小スケール", &mParamObj) {}
    ~ReduceFilter() override;

    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doCalcResultInfo_(MultiFilterResultInfo* result_info) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;

    void drawReduce_(agl::DrawContext* draw_context, MultiFilterDrawContext* context,
                     FilterScale scale) const;

private:
    Parameter<f32> mOffsetAdjust;  // 0x118
    Parameter<s32> mReduceScale;   // 0x138
};

KSYS_CHECK_SIZE_NX150(ReduceFilter, 0x158);

}  // namespace agl::utl
