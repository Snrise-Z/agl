#pragma once

#include <basis/seadTypes.h>

namespace sead {
template <typename T>
struct Vector4;
}

namespace agl {

// Helpers that pack host data into the endianness and component layout the GPU expects.
class Endian {
public:
    static u64 toTextureFloat16(const sead::Vector4<float>& value);
};

}  // namespace agl
