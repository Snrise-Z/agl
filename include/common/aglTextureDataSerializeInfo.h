#pragma once

#include <basis/seadTypes.h>

namespace agl {

// Where a serialized texture is written and its size in bytes.
struct TextureDataSerializeInfo {
    u8* mBuffer;  // 0x0
    u32 mSize;    // 0x8
};

}  // namespace agl
