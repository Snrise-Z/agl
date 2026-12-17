#include "driver/aglNVNimage.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "driver/aglGraphicsDriverMgr.h"

namespace agl::driver {

NVNimage_::NVNimage_() : mImageId(0) {}

NVNimage_::~NVNimage_() = default;

void NVNimage_::updateImageId(s32 id) {
    mImageId = nvnDeviceGetImageHandle(GraphicsDriverMgr::instance()->getNVNDevice(), id);
}

}  // namespace agl::driver
