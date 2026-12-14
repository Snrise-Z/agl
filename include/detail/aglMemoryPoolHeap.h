#pragma once

#include <basis/seadTypes.h>
#include "detail/aglGPUMemBlockMgr.h"

namespace sead {
class Heap;
}

namespace agl {

class GPUMemBlockBase;

namespace detail {

class MemoryPoolHeap {
    friend class ::agl::GPUMemBlockBase;

public:
    MemoryPoolHeap(void*, u64, u64, const MemoryPoolType&, void*, u64, GPUMemBlockMgrHeapEx*);
    ~MemoryPoolHeap();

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
};

}  // namespace detail
}  // namespace agl
