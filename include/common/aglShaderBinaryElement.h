#pragma once

#include <basis/seadTypes.h>

namespace agl {

// One reflected attribute, uniform, sampler or image of a compiled shader binary. The reflection
// data of the binary is packed, so this struct is packed as well.
struct ShaderBinaryElement {
    const char* mName;  // 0x0
    u32 mLocation;      // 0x8
} __attribute__((packed));
static_assert(sizeof(ShaderBinaryElement) == 0xc, "agl::ShaderBinaryElement size mismatch");

}  // namespace agl
