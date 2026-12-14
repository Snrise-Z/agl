#pragma once

#include "utility/aglImageFilter2D.h"
#include "utility/aglMultiFilterUnit.h"

namespace agl::utl {

class BlurFilter : public MultiFilterUnit {
public:
    BlurFilter(int index);
    ~BlurFilter() override;

    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;

    void drawBlur_(agl::DrawContext* draw_context, MultiFilterDrawContext* context, BlurType type,
                   ImageFilter2D::GaussianKernel kernel) const;

private:
    Parameter<s32> mBlurType;        // 0x118
    Parameter<s32> mBlurNum;         // 0x138
    Parameter<s32> mGaussianKernel;  // 0x158
};

KSYS_CHECK_SIZE_NX150(BlurFilter, 0x178);

}  // namespace agl::utl
