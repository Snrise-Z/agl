#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadListImpl.h>
#include <container/seadOffsetList.h>
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"

namespace sead {
class Heap;
}

namespace agl::utl {

// Hands out the GPU memory of one texture memory region. The region is split into blocks that
// are kept in the free list in address order and are split up as they are allocated.
class TextureMemoryAllocator {
public:
    // The GPU memory pool that backs the textures of one storage class.
    struct Storage {
        GPUMemBlock<u8> mBlock;  // 0x0
        u32 mStorageClass;       // 0x38
    };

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

    // A piece of the memory region. The address is the block's offset inside the region.
    class MemoryBlock {
    public:
        // Empty, but the original allocates the block array with the element count cookie that the
        // compiler adds for a type with a destructor.
        ~MemoryBlock() {}
        GPUMemVoidAddr mAddr{};         // 0x0
        u64 mSize;                      // 0x18
        GPUMemAddrBase mImageAddr;      // 0x20
        GPUMemAddrBase mMipAddr;        // 0x38
        GPUMemAddrBase mSecondaryAddr;  // 0x50
        sead::ListNode mListNode;       // 0x68
        s32 mStorageClass;              // 0x78
    };

    TextureMemoryAllocator();
    virtual ~TextureMemoryAllocator();

    void initialize(GPUMemVoidAddr addr, sead::Buffer<Storage>* storage, u64 size, s32 block_count,
                    sead::Heap* heap);
    MemoryBlock* alloc(const AllocateArg& arg, GPUMemVoidAddr* addr, bool fromHead);
    bool alloc_(MemoryBlock* block, const AllocateArg& arg, GPUMemVoidAddr* addr, bool fromHead);
    void free(MemoryBlock* block, bool deleteBlock);
    void dumpDetail() const;
    bool isOverwrapperd(const TextureMemoryAllocator& other) const;
    static void setupStorage(sead::Buffer<Storage>* storage, GPUMemVoidAddr addr, u64 size,
                             sead::Heap* heap);

private:
    // One storage class that the texture formats need, and whether its storage is GPU cached.
    struct StorageClassEntry {
        u32 mStorageClass;  // 0x0
        bool mGpuCached;    // 0x4
    };

    // Combines block with the free block that precedes it if the two are adjacent.
    void combineWithPreviousBlock_(MemoryBlock* block);

public:
    GPUMemVoidAddr mMemAddr{};                  // 0x8
    u64 mEndAddr;                               // 0x20
    u64 mAllocatedSize = 0;                     // 0x28
    sead::Buffer<MemoryBlock> mBlockBuffer;     // 0x30
    sead::OffsetList<MemoryBlock> mUsedList;    // 0x40
    sead::OffsetList<MemoryBlock> mFreeList;    // 0x58
    sead::OffsetList<MemoryBlock> mSpareList;   // 0x70
    sead::Heap* mSeparateHeap = nullptr;        // 0x88
    sead::Buffer<Storage>* mStorage = nullptr;  // 0x90
    u8 mFlags = 0;                              // 0x98
    u8 _99[0xa0 - 0x99];
};

KSYS_CHECK_SIZE_NX150(TextureMemoryAllocator::Storage, 0x40);
KSYS_CHECK_SIZE_NX150(TextureMemoryAllocator::MemoryBlock, 0x80);
KSYS_CHECK_SIZE_NX150(TextureMemoryAllocator, 0xa0);

}  // namespace agl::utl
