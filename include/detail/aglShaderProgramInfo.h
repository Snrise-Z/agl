#pragma once

#include <basis/seadTypes.h>

namespace agl::detail {

// A built-in shader program and the index of the archive that contains it.
struct ShaderProgramInfo {
    s32 archiveIndex;  // 0x00
    const char* name;  // 0x08
};

}  // namespace agl::detail
