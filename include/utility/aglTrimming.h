#pragma once

#include "utility/aglMultiFilterUnit.h"

namespace agl::utl {

class Trimming : public MultiFilterUnit {
public:
    Trimming(int index);
    ~Trimming() override;

    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doCalcResultInfo_(MultiFilterResultInfo* result_info) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;

private:
    Parameter<sead::Vector2f> mTrimCenter;  // 0x118
    Parameter<sead::Vector2f> mTrimScale;   // 0x138
};

KSYS_CHECK_SIZE_NX150(Trimming, 0x158);

}  // namespace agl::utl
