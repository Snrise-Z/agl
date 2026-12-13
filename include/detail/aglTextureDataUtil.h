#pragma once

#include <nn/gfx/gfx_Enum.h>
#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include "common/aglTextureEnum.h"

namespace agl::detail {

class TextureDataUtil {
public:
    static NVNformat convFormatAGLToDriver(TextureFormat format);
    static TextureFormat convFormatNNGfxToAGL(nn::gfx::ImageFormat format);
};

}  // namespace agl::detail
