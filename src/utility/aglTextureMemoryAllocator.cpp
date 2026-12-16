#include "utility/aglTextureMemoryAllocator.h"

#include <basis/seadNew.h>
#include <heap/seadHeap.h>
#include "common/aglTextureEnum.h"
#include "common/aglTextureFormatInfo.h"
#include "detail/aglSurface.h"

namespace agl::utl {

namespace {

// The storage class table holds one entry per texture format.
constexpr s32 cStorageClassNum = static_cast<s32>(TextureFormat::cTextureFormat_Num);

// Memory that is GPU cached is compressible as well.
constexpr MemoryAttribute cAttributeGpuCached =
    static_cast<MemoryAttribute>(static_cast<u32>(MemoryAttribute::CompressibleMemory) |
                                 static_cast<u32>(MemoryAttribute::GpuCached));

}  // namespace

TextureMemoryAllocator::TextureMemoryAllocator() {
    const s32 node_offset = offsetof(MemoryBlock, mListNode);

    mUsedList.initOffset(node_offset);
    mFreeList.initOffset(node_offset);
    mSpareList.initOffset(node_offset);

    mUsedList.clear();
    mFreeList.clear();
    mSpareList.clear();
}

TextureMemoryAllocator::~TextureMemoryAllocator() {
    mBlockBuffer.freeBuffer();
}

// NON_MATCHING: the spare list loop is lowered with a signed compare and an up-counter instead of
// the original's zero test and count-down; the logic and the stores are identical.
void TextureMemoryAllocator::initialize(GPUMemVoidAddr addr, sead::Buffer<Storage>* storage,
                                        u64 size, s32 block_count, sead::Heap* heap) {
    if (size == 0)
        return;

    mStorage = storage;

    if (block_count > 0) {
        MemoryBlock* buffer = new (heap, 8, std::nothrow) MemoryBlock[block_count];
        if (buffer != nullptr)
            mBlockBuffer = sead::Buffer<MemoryBlock>(block_count, buffer);
    }

    MemoryBlock* entry = mBlockBuffer.getBufferPtr();
    const s32 block_num = mBlockBuffer.size();
    for (s32 i = 0; i < block_num; ++i, ++entry) {
        entry->mSize = 0;
        entry->mStorageClass = 0;
        mSpareList.pushBack(entry);
    }

    // The first block covers the whole memory region and is the only one that is free.
    MemoryBlock* block = mSpareList.popBack();
    block->mAddr = addr;
    block->mSize = static_cast<u32>(size);
    mFreeList.pushBack(block);

    mMemAddr = block->mAddr;
    mEndAddr = block->mAddr.mAlignmentAddr + block->mSize;
}

TextureMemoryAllocator::MemoryBlock*
TextureMemoryAllocator::alloc(const AllocateArg& arg, GPUMemVoidAddr* addr, bool fromHead) {
    if (!mMemAddr.isValid())
        return nullptr;

    // Blocks are handed out from the low end of the region or from its high end.
    if (fromHead) {
        for (MemoryBlock* block = mFreeList.front(); block != nullptr;
             block = mFreeList.next(block)) {
            if (alloc_(block, arg, addr, true))
                return block;
        }
    } else {
        for (MemoryBlock* block = mFreeList.back(); block != nullptr;
             block = mFreeList.prev(block)) {
            if (alloc_(block, arg, addr, false))
                return block;
        }
    }

    return nullptr;
}

// NON_MATCHING: only register allocation, instruction scheduling and the stack frame size differ
// (this build spills one more callee-saved register); the logic is identical.
bool TextureMemoryAllocator::alloc_(MemoryBlock* block, const AllocateArg& arg,
                                    GPUMemVoidAddr* addr_out, bool fromHead) {
    u64 size = arg.mTotalSize;
    if ((mFlags & 1) != 0)
        size = (size + 0xffff) & ~u64(0xffff);

    if (block->mSize < size)
        return false;

    if (block->mSize > size) {
        // The block is bigger than the allocation, so it is split up in two.
        MemoryBlock* remainder = mSpareList.popBack();
        remainder->mSize = block->mSize - size;

        if (fromHead) {
            remainder->mAddr.mMemoryPool = block->mAddr.mMemoryPool;
            remainder->mAddr.mAlignmentAddr = block->mAddr.mAlignmentAddr + size;
            remainder->mAddr.mAddress = block->mAddr.mAddress;
            mFreeList.insertAfter(block, remainder);
        } else {
            remainder->mAddr = block->mAddr;
            block->mAddr.mAlignmentAddr += static_cast<u32>(remainder->mSize);
            mFreeList.insertBefore(block, remainder);
        }
    }

    block->mSize = size;

    GPUMemAddrBase mem_addr;
    if (mSeparateHeap != nullptr) {
        // The image, mip and secondary addresses live in their own memory pool.
        GPUMemBlock<u8>* gpu_block = new (mSeparateHeap, 8) GPUMemBlock<u8>;
        gpu_block->allocBuffer_(size, mSeparateHeap,
                                fromHead ? static_cast<s32>(arg.mAlignment) :
                                           -static_cast<s32>(arg.mAlignment),
                                MemoryAttribute::CompressibleMemory);
        mem_addr = GPUMemAddrBase(*gpu_block, 0);
        block->mSecondaryAddr = mem_addr;
    } else {
        block->mSecondaryAddr.invalidate();
        mem_addr.mMemoryPool = static_cast<detail::MemoryPool*>(block->mAddr.mMemoryPool);
        mem_addr.mAlignmentAddr = static_cast<int>(block->mAddr.mAlignmentAddr);
        mem_addr.mMemoryBlock = reinterpret_cast<GPUMemBlockBase*>(block->mAddr.mAddress);

        // If the textures of the requested storage class use their own memory pool, the
        // allocation is handed out from that pool instead.
        if (mStorage != nullptr) {
            s32 storage_class = -1;

            for (s32 i = 0; i < mStorage->size(); ++i) {
                Storage& entry = (*mStorage)[i];

                if (entry.mStorageClass != arg.mStorageClass)
                    continue;

                if (entry.mBlock.getMemoryBufferSize() != 0)
                    mem_addr =
                        GPUMemAddrBase(GPUMemAddrBase(entry.mBlock, 0), mem_addr.mAlignmentAddr);

                storage_class = static_cast<s32>(arg.mStorageClass);
                break;
            }

            block->mStorageClass = storage_class;
        }
    }

    // The image starts at the aligned address, the mip map levels follow the image.
    mem_addr.roundUp(arg.mAlignment);
    block->mImageAddr = mem_addr;
    mem_addr = GPUMemAddrBase(mem_addr, static_cast<int>(arg.mStorageSize));

    if (arg.mMipSize != 0) {
        mem_addr.roundUp(arg.mAlignment);
        block->mMipAddr = mem_addr;
    } else {
        block->mMipAddr.invalidate();
    }

    if (addr_out != nullptr && arg.mSecondarySize != 0) {
        mem_addr.roundUp(arg.mSecondaryAlignment);
        *addr_out = mem_addr.getVoidAddr();
        mem_addr = GPUMemAddrBase(mem_addr, static_cast<int>(arg.mSecondarySize));
    }

    mFreeList.erase(block);
    mUsedList.pushBack(block);
    mAllocatedSize += block->mSize;

    return true;
}

inline void TextureMemoryAllocator::combineWithPreviousBlock_(MemoryBlock* block) {
    MemoryBlock* prev = mFreeList.prev(block);
    if (prev == nullptr)
        return;

    if (prev->mAddr.mAlignmentAddr + static_cast<u32>(prev->mSize) != block->mAddr.mAlignmentAddr)
        return;

    block->mAddr = prev->mAddr;
    block->mSize += prev->mSize;

    mFreeList.erase(prev);
    mSpareList.pushBack(prev);
}

// NON_MATCHING: only register allocation and instruction scheduling differ, and the null checks of
// the list accessors are folded into a compare against the node offset instead of a subtraction.
void TextureMemoryAllocator::free(MemoryBlock* block, bool deleteBlock) {
    mAllocatedSize -= block->mSize;

    if (block->mSecondaryAddr.isValid()) {
        if (deleteBlock)
            block->mSecondaryAddr.deleteGPUMemBlock();
        block->mSecondaryAddr.invalidate();
    }

    mUsedList.erase(block);

    if (mFreeList.front() == nullptr) {
        mFreeList.pushFront(block);
        return;
    }

    // Look for the free block that this one has to be inserted before to keep the free list in
    // address order.
    for (MemoryBlock* next = mFreeList.front(); next != nullptr; next = mFreeList.next(next)) {
        const u32 block_end_addr = block->mAddr.mAlignmentAddr + static_cast<u32>(block->mSize);

        if (next->mAddr.mAlignmentAddr < block_end_addr)
            continue;

        mFreeList.insertBefore(next, block);

        // The following block is part of the same allocation if it starts where this one ends.
        if (next->mAddr.mAlignmentAddr == block_end_addr) {
            block->mSize += next->mSize;
            mFreeList.erase(next);
            mSpareList.pushBack(next);
        }

        combineWithPreviousBlock_(block);
        break;
    }

    if (!mFreeList.isNodeLinked(block)) {
        mFreeList.pushBack(block);
        combineWithPreviousBlock_(block);
    }

    // The dump of the free list that closes the original is compiled out in release builds
    // (SEAD_DEBUG is off), so only the walk is left.
    for (auto it = mFreeList.begin(); it != mFreeList.end(); ++it) {
    }
}

// NON_MATCHING: the null check of the list accessor is folded into a compare against the node
// offset instead of a subtraction in this build; the lists that are walked are the same.
void TextureMemoryAllocator::dumpDetail() const {
    // The dump of each block is compiled out in release builds (SEAD_DEBUG is off), so only the
    // walks of the free list and of the used list are left.
    for (const MemoryBlock* block = mFreeList.front(); block != nullptr;
         block = mFreeList.next(block)) {
    }

    for (const MemoryBlock* block = mUsedList.front(); block != nullptr;
         block = mUsedList.next(block)) {
    }
}

// NON_MATCHING: an empty free list is handled with an early return instead of the original's zero
// default, and the null checks of the list accessors are folded into a compare against the node
// offset instead of a subtraction; both forms compare the same two addresses.
bool TextureMemoryAllocator::isOverwrapperd(const TextureMemoryAllocator& other) const {
    if (mFreeList.isEmpty())
        return false;

    const MemoryBlock* tail = mFreeList.back();
    u32 this_addr = 0;
    if (tail != nullptr)
        this_addr = tail->mAddr.mAlignmentAddr;

    const MemoryBlock* head = other.mFreeList.front();
    u32 other_end_addr = 0;
    if (head != nullptr)
        other_end_addr = head->mAddr.mAlignmentAddr + static_cast<u32>(head->mSize);

    return other_end_addr < this_addr;
}

// NON_MATCHING: only register allocation and instruction scheduling differ, including where the
// 32-bit conversion of the region size is placed; the logic is identical.
void TextureMemoryAllocator::setupStorage(sead::Buffer<Storage>* storage, GPUMemVoidAddr addr,
                                          u64 size, sead::Heap* heap) {
    // Collects the storage classes that the texture formats need. Formats that share a layout
    // also share one storage block.
    StorageClassEntry entries[cStorageClassNum] = {};
    sead::Buffer<StorageClassEntry> entry_table(entries);
    s32 count = 0;

    auto add_storage_class = [&](u32 storage_class, bool gpu_cached) {
        for (s32 i = 0; i < count; ++i) {
            if (entry_table[i].mStorageClass == storage_class)
                return;
        }

        StorageClassEntry& entry = entry_table[count];
        entry.mStorageClass = storage_class;
        entry.mGpuCached = gpu_cached;
        ++count;
    };

    auto add_format = [&](TextureFormat format, TextureAttribute attribute) {
        detail::Surface surface;
        surface.initialize(TextureType::cTextureType_2D, format, 1, attribute, MultiSampleType(0));
        surface.initializeSize(0x80, 0x80, 1);
        surface.calcSizeAndAlignment();
        add_storage_class(surface.mStorageClass, false);
    };

    for (s32 i = 1; i < cStorageClassNum; ++i) {
        const TextureFormat format = static_cast<TextureFormat>(i);

        add_format(format, static_cast<TextureAttribute>(0));
        add_format(format, static_cast<TextureAttribute>(2));

        // The linear layout is only used by uncompressed formats.
        if (!TextureFormatInfo::isCompressed(format))
            add_format(format, static_cast<TextureAttribute>(1));
    }

    if (count == 0)
        return;

    storage->tryAllocBuffer(count, heap);

    const s32 region_size = static_cast<s32>(size);

    for (s32 i = 0; i < storage->size(); ++i) {
        Storage& entry = (*storage)[i];
        const StorageClassEntry& storage_class = entry_table[i];

        entry.mStorageClass = storage_class.mStorageClass;

        const MemoryAttribute attribute =
            storage_class.mGpuCached ? cAttributeGpuCached : MemoryAttribute::CompressibleMemory;
        entry.mBlock.setVirtual_(region_size, heap, attribute, addr,
                                 static_cast<s32>(entry.mStorageClass));

        // The original builds, but does not use, this address.
        GPUMemAddrBase gpu_addr(entry.mBlock, 0);
    }
}

}  // namespace agl::utl
