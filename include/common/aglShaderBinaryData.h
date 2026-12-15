#pragma once

#include <basis/seadTypes.h>

#include "common/aglShaderBinarySymbol.h"

namespace agl {

// Header of a compiled shader binary. The binary is packed, so the pointers are not naturally
// aligned.
struct ShaderBinaryData {
    u64 mCodeOffset;               // 0x0
    u32 _8;                        // 0x8
    const void* mControl;          // 0xc
    u32 mNumSymbols;               // 0x14
    ShaderBinarySymbol* mSymbols;  // 0x18
} __attribute__((packed));

}  // namespace agl
