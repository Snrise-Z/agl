#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include "common/aglGPUMemAddr.h"

namespace sead {
class Heap;
}

namespace agl::utl {

class TextureMemoryAllocator {
public:
    struct Storage;

    struct AllocateArg {
        u32 mStorageClass;        // 0x0
        u32 mTotalSize;           // 0x4
        u32 mStorageSize;         // 0x8
        u32 mMipSize;             // 0xc
        u32 mAlignment;           // 0x10
        u32 mSecondarySize;       // 0x14
        u32 mSecondaryAlignment;  // 0x18
        u32 _1c;                  // 0x1c
    };

    class MemoryBlock {
    public:
        u8 _0[0x20];
        GPUMemVoidAddr mImageAddr;      // 0x20
        GPUMemVoidAddr mMipAddr;        // 0x38
        GPUMemVoidAddr mSecondaryAddr;  // 0x50
    };

    TextureMemoryAllocator();
    ~TextureMemoryAllocator();

    void initialize(GPUMemVoidAddr, sead::Buffer<Storage>*, u64, s32, sead::Heap*);
    MemoryBlock* alloc(const AllocateArg&, GPUMemVoidAddr*, bool);
    bool alloc_(MemoryBlock*, const AllocateArg&, GPUMemVoidAddr*, bool);
    void free(MemoryBlock*, bool);
    void dumpDetail() const;
    bool isOverwrapperd(const TextureMemoryAllocator&) const;
    void setupStorage(sead::Buffer<Storage>*, GPUMemVoidAddr, u64, sead::Heap*);

    u8 _0[0x28];
    u64 mAllocatedSize;  // 0x28
    u8 _30[0xa0 - 0x30];
};

}  // namespace agl::utl
