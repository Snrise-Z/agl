#pragma once

#include <basis/seadTypes.h>

namespace agl {

// The 26 byte footer of a TGA 2.0 file.
#pragma pack(push, 1)
struct TGAFooter {
    u32 mExtensionAreaOffset;  // 0x0
    u32 mDeveloperDirOffset;   // 0x4
    char mSignature[18];       // 0x8, "TRUEVISION-XFILE."
};
#pragma pack(pop)

static_assert(sizeof(TGAFooter) == 0x1a);

}  // namespace agl
