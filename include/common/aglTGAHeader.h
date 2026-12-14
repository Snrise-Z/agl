#pragma once

#include <basis/seadTypes.h>

namespace agl {

// The 18 byte header of a TGA file. See the TGA specification for the meaning of the fields.
#pragma pack(push, 1)
struct TGAHeader {
    u8 mIdLength;                  // 0x0
    u8 mColorMapType;              // 0x1
    u8 mImageType;                 // 0x2
    u16 mColorMapFirstEntryIndex;  // 0x3
    u16 mColorMapLength;           // 0x5
    u8 mColorMapEntrySize;         // 0x7
    u16 mXOrigin;                  // 0x8
    u16 mYOrigin;                  // 0xa
    u16 mWidth;                    // 0xc
    u16 mHeight;                   // 0xe
    u8 mPixelDepth;                // 0x10
    u8 mImageDescriptor;           // 0x11
};
#pragma pack(pop)

static_assert(sizeof(TGAHeader) == 0x12);

}  // namespace agl
