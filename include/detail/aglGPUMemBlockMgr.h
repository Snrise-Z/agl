#pragma once

#include <nvn/nvn.h>
#include <container/seadPtrArray.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadBitFlag.h>
#include <prim/seadTypedBitFlag.h>
#include <thread/seadCriticalSection.h>
#include "common/aglGPUCommon.hpp"
#include "detail/aglMemoryPoolType.h"

namespace agl {
class GPUMemBlockBase;
}

namespace agl::detail {

class MemoryPoolHeap;

constexpr u64 cGPUPhysicalMemorySizeAlignment = 0x1000;

class MemoryPool {
public:
    MemoryPool();

    void initialize(void* storage_1, u64 storage_2, const MemoryPoolType& flags);
    void initialize(void* map_virtual_1, u64 storage, const MemoryPoolType& flags,
                    const MemoryPool& map_virtual_2, s32 map_virtual_3);

    void finalize();

    const MemoryPoolType& getMemoryType() const { return mMemoryType; }

private:
    NVNmemoryPool mDriverPool;
    MemoryPoolType mMemoryType;
    uint32_t idk;
};
static_assert(sizeof(MemoryPool) == 0x108);

class GPUMemBlockMgrHeapEx : public sead::hostio::Node, public sead::IDisposer {
public:
    GPUMemBlockMgrHeapEx(sead::Heap* p_heap);
    ~GPUMemBlockMgrHeapEx() override;

    void finalize();
    void freeMemoryPoolHeap(MemoryPoolHeap* p_heap);
    bool tryAlloc(GPUMemBlockBase* p_block, u64 size, s32 alignment, u64 alloc_size,
                  s32 alloc_alignment, u64 min_size, u64 max_blocks, const MemoryPoolType& type,
                  bool enable_sharing, bool debug);

    sead::Heap* getHeap() const { return getDisposerHeap_(); }

private:
    friend class MemoryPoolHeap;

    s32 mAllowSharing;                    // 0x28
    MemoryPoolHeap* mMemoryPoolHeapHead;  // 0x30
    MemoryPoolHeap* mMemoryPoolHeapTail;  // 0x38
    sead::CriticalSection mCS;            // 0x40
};
#if not SEAD_HOSTIO_NONVIRTUAL
static_assert(sizeof(GPUMemBlockMgrHeapEx) == 0x80);
#else
static_assert(sizeof(GPUMemBlockMgrHeapEx) == 0x78);
#endif

enum class GPUMemBlockMgrFlags : u8 {
    MemoryPoolRelated = 1 << 0,
    EnablePoolSharing = 1 << 1,
    Debug = 1 << 2
};

class GPUMemBlockMgr : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(GPUMemBlockMgr)
    friend class GPUMemBlockMgrHeapEx;

public:
    GPUMemBlockMgr();
    virtual ~GPUMemBlockMgr();

    void initialize(sead::Heap* heap1, sead::Heap* heap2);
    bool tryAllocMemory(GPUMemBlockBase* block, sead::Heap* heap, u64 size, s32 alignment,
                        MemoryAttribute attribute);
    void setMinBlockSize(u64 size) { mMinBlockSize = size; }
    void enableSharedMemoryPool(bool enabled);
    static u64 calcGPUMemorySize(u64 userSize);
    static s32 calcGPUMemoryAlignment(s32 userAlignment);

#ifdef SEAD_DEBUG
    void listenPropertyEvent(const sead::hostio::PropertyEvent* event) override;
    void genMessage(sead::hostio::Context* context) override;
#endif

private:
    // The manager heaps are kept sorted by their disposer heap so that the heap of a block can be
    // looked up with a binary search.
    GPUMemBlockMgrHeapEx* findGPUMemBlockMgrHeapEx_(sead::Heap* p_heap, int* p_outIndex) {
        s32 low = 0;
        s32 high = mMngrHeaps.size() - 1;
        while (low <= high) {
            const s32 mid = (low + high) / 2;
            GPUMemBlockMgrHeapEx* p_heap_ex = mMngrHeaps(mid);
            const s64 diff = reinterpret_cast<intptr_t>(p_heap_ex->getHeap()) -
                             reinterpret_cast<intptr_t>(p_heap);
            if (diff == 0) {
                *p_outIndex = mid;
                return p_heap_ex;
            }
            if (diff < 0)
                low = mid + 1;
            else
                high = mid - 1;
        }
        return nullptr;
    }

    sead::CriticalSection mCS;
    sead::PtrArray<GPUMemBlockMgrHeapEx> mMngrHeaps;
    size_t mMinBlockSize;
    sead::TypedBitFlag<GPUMemBlockMgrFlags> mFlags;
};
static_assert(sizeof(GPUMemBlockMgr) == 0x88);

}  // namespace agl::detail
