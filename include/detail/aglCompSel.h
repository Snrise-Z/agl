#pragma once

#include <basis/seadTypes.h>
#include "common/aglTextureEnum.h"

namespace agl::detail {

// The component selection of a texture: a fixed zero/one or the R/G/B/A channel.
class CompSel {
public:
    CompSel() : mCompSel0(2), mCompSel1(3), mCompSel2(4), mCompSel3(5) {}
    void setDefault(TextureFormat format);

    u8 mCompSel0;  // 0x0
    u8 mCompSel1;  // 0x1
    u8 mCompSel2;  // 0x2
    u8 mCompSel3;  // 0x3
};

}  // namespace agl::detail
