#pragma once

#include <basis/seadTypes.h>

namespace agl {

// One reflected uniform block or shader storage block of a compiled shader binary.
struct ShaderBinarySymbol {
    const char* mName;  // 0x0
    u32 mLocation;      // 0x8
    u32 mIndex;         // 0xc
};
static_assert(sizeof(ShaderBinarySymbol) == 0x10, "agl::ShaderBinarySymbol size mismatch");

}  // namespace agl
