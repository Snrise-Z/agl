#include "common/aglRenderTarget.h"

#include "driver/aglNVNMgr.h"

namespace agl {

RenderTargetColor::~RenderTargetColor() {}

RenderTargetDepth::~RenderTargetDepth() {}

void RenderTargetColor::invalidateGPUCache(DrawContext* draw_context) const {
    driver::NVNMgr::instance()->invalidateGPUCacheColor(draw_context, mImageByteSize);
}

}  // namespace agl
