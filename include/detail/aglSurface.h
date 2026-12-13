#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include "common/aglTextureEnum.h"

namespace agl::detail {

struct SurfaceBase;

class Surface {
public:
    Surface();
    void initialize(TextureType, TextureFormat, u32, TextureAttribute, MultiSampleType);
    void initializeSize(u32, u32, u32);
    void copyFrom(const SurfaceBase&);
    void calcSizeAndAlignment();
    void setupNVNtextureBuilder(NVNtextureBuilder*) const;
    void printInfo() const;
    void copyFrom(const NVNtexture&);

    u16 mWidth;           // 0x0
    u16 mHeight;          // 0x2
    u16 mDepth;           // 0x4
    u16 mDriverFormat;    // 0x6
    u8 mMultiSampleType;  // 0x8
    u8 mMipLevelNum;      // 0x9
    u16 mTextureType;     // 0xa
    u32 mAlignment;       // 0xc
    u32 mStorageSize;     // 0x10
    u32 mMipSize;         // 0x14
    u16 mStorageClass;    // 0x18
    u8 mAttribute;        // 0x1a
    u8 mPixelByteSize;    // 0x1b
    u32 _1c;              // 0x1c
    u8 mCompSel0;         // 0x20
    u8 mCompSel1;         // 0x21
    u8 mCompSel2;         // 0x22
    u8 mCompSel3;         // 0x23
};

struct SurfaceBase {
    void* _0;
    void* _8;
    void* _10;
};

}  // namespace agl::detail
