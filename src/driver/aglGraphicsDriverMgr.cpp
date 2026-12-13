#include "driver/aglGraphicsDriverMgr.h"

namespace agl::driver {
SEAD_SINGLETON_DISPOSER_IMPL(GraphicsDriverMgr)

GraphicsDriverMgr::GraphicsDriverMgr() {
    mDefaultCommandBuffer = nullptr;
    mDevice = nullptr;
}

GraphicsDriverMgr::~GraphicsDriverMgr() = default;
}  // namespace agl::driver
