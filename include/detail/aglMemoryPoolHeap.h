#pragma once

#include <basis/seadTypes.h>
#include <heap/seadSeparateHeap.h>
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "detail/aglGPUMemBlockMgr.h"

namespace sead {
class Heap;
}

namespace agl {

class GPUMemBlockBase;

namespace detail {

// Base address of the GPU memory region that backs a memory pool heap.
constexpr u64 cMemoryPoolHeapBaseOffset = 0x100000;

class MemoryPoolHeap {
    friend class ::agl::GPUMemBlockBase;
    friend class GPUMemBlockMgrHeapEx;

public:
    MemoryPoolHeap(void* buffer, u64 size, u64 areaSize, const MemoryPoolType& type,
                   GPUMemBlockMgrHeapEx* p_manager)
        : mpManager(p_manager), mMemoryHeap(nullptr), mMemoryBuffer(buffer), mpHead(nullptr),
          mpNext(nullptr) {
        mMemoryHeap = sead::SeparateHeap::create(
            "gpu", reinterpret_cast<u8*>(this) + sizeof(MemoryPoolHeap), areaSize,
            reinterpret_cast<void*>(cMemoryPoolHeapBaseOffset), size, false);
        mMemoryPool.initialize(mMemoryBuffer, size, type);
    }
    ~MemoryPoolHeap() {
        GPUMemBlockBase* block = mpHead;
        while (block != nullptr) {
            GPUMemBlockBase* next = block->mpTail;
            block->clear();
            block = next;
        }
        mpHead = nullptr;

        mMemoryPool.finalize();

        if (mMemoryHeap != nullptr) {
            mMemoryHeap->destroy();
            mMemoryHeap = nullptr;
        }

        if (mMemoryBuffer != nullptr) {
            mpManager->getHeap()->free(mMemoryBuffer);
            mMemoryBuffer = nullptr;
        }
    }

    static MemoryPoolHeap* create(u64, s32, u64, s32, u64, u64, const MemoryPoolType&,
                                  GPUMemBlockMgrHeapEx*);
    static void destroy(MemoryPoolHeap*);

    void pushBack(GPUMemBlockBase*);
    u64* allocFromMemoryPool(u64, s32);
    void freeToHeap(GPUMemBlockBase*);
    bool isAllocatable(const MemoryPoolType&, u64, s32) const;

private:
    GPUMemBlockMgrHeapEx* mpManager;  // 0x0
    sead::Heap* mMemoryHeap;          // 0x8
    void* mMemoryBuffer;              // 0x10
    MemoryPool mMemoryPool;           // 0x18
    GPUMemBlockBase* mpHead;          // 0x120
    MemoryPoolHeap* mpNext;           // 0x128
};
KSYS_CHECK_SIZE_NX150(MemoryPoolHeap, 0x130);

}  // namespace detail
}  // namespace agl
