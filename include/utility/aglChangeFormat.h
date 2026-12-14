#pragma once

#include "utility/aglMultiFilterUnit.h"

namespace agl::utl {

class ChangeFormat : public MultiFilterUnit {
public:
    ChangeFormat(int index);
    ~ChangeFormat() override;

    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doCalcResultInfo_(MultiFilterResultInfo* result_info) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;

private:
    Parameter<s32> mFormat;    // 0x118
    Parameter<s32> mCompSelR;  // 0x138
    Parameter<s32> mCompSelG;  // 0x158
    Parameter<s32> mCompSelB;  // 0x178
    Parameter<s32> mCompSelA;  // 0x198
};

KSYS_CHECK_SIZE_NX150(ChangeFormat, 0x1b8);

}  // namespace agl::utl
