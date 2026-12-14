#pragma once

#include "utility/aglMultiFilterUnit.h"

namespace agl::pfx {
class ColorCorrection;
}  // namespace agl::pfx

namespace agl::utl {

class ColorCorrectionFilter : public MultiFilterUnit {
public:
    ColorCorrectionFilter(int index)
        : MultiFilterUnit(FilterType::cFilterType_ColorCorrection, index) {}
    ~ColorCorrectionFilter() override;

    void doInitialize_(sead::Heap* heap) override;
    void doDestroy_() override;
    void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const override;
    void doResetParameters_() override;
    void doGenMessage_(sead::hostio::Context* context) override;
    void doListenPropertyEvent_(const sead::hostio::PropertyEvent* event) override;

private:
    agl::pfx::ColorCorrection* mColorCorrection = nullptr;  // 0x118
};

KSYS_CHECK_SIZE_NX150(ColorCorrectionFilter, 0x120);

}  // namespace agl::utl
