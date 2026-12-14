#pragma once

#include <basis/seadTypes.h>

namespace agl::lyr {

/// Selects which rendering framework a render pass belongs to.
enum class FrameworkType : s32 {
    Main = 0,
    Sub = 1,
};

}  // namespace agl::lyr
