#pragma once

#include <basis/seadTypes.h>
#include <prim/seadSafeString.h>

namespace sead {
class Heap;
}

namespace agl {

/// Arguments used to initialize the agl library.
class InitArg {
public:
    InitArg();

    sead::Heap* mHeap;                 // 0x00
    u64 mWorkHeapSize;                 // 0x08
    sead::Heap* mDebugHeap;            // 0x10
    u64 mDebugHeapSize;                // 0x18
    s32 mDynamicTextureCount;          // 0x20
    u64 mDynamicTextureAllocSize;      // 0x28
    u64 mDynamicTextureHeapSize;       // 0x30
    u64 mDynamicUniformBlockHeapSize;  // 0x38
    u64 mMinBlockSize;                 // 0x40
    u32 _48;                           // 0x48
    u32 _4c;                           // 0x4c
    sead::FixedSafeString<256> mName;  // 0x50
    bool mArchiveOptions;              // 0x168
    bool mFileIOCheckout;              // 0x169
    bool _16a;                         // 0x16a
};

}  // namespace agl
