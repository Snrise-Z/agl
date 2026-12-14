#pragma once

#include "utility/aglMultiFilterUnit.h"

namespace agl::utl {

class ColorDrift : public MultiFilterUnit {
public:
    ColorDrift(int index);
    ~ColorDrift() override;

    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;

private:
    Parameter<sead::Vector2f> mDriftR;  // 0x118
    Parameter<sead::Vector2f> mDriftG;  // 0x138
    Parameter<sead::Vector2f> mDriftB;  // 0x158
};

KSYS_CHECK_SIZE_NX150(ColorDrift, 0x178);

}  // namespace agl::utl
