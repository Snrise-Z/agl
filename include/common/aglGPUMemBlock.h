#pragma once

#include <nn/gfx/gfx_Types.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <container/seadPtrArray.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadTypedBitFlag.h>
#include <thread/seadCriticalSection.h>
#include "common/aglGPUCommon.hpp"

namespace agl {

namespace detail {
class MemoryPool;
class MemoryPoolHeap;
}  // namespace detail

namespace perf {
class GPUTimeStampArray;
}  // namespace perf

namespace cull {
class OcclusionQuery;
}  // namespace cull

class GPUMemBlockBase {
public:
    GPUMemBlockBase();
    virtual ~GPUMemBlockBase();

    void clear();
    void freeBuffer();
    void free();
    void allocBuffer_(u64, sead::Heap*, s32, MemoryAttribute);
    bool tryAllocBuffer_(u64, sead::Heap*, s32, MemoryAttribute);
    void setBuffer_(u64, void*, void*, MemoryAttribute);
    void setVirtual_(u64, sead::Heap*, MemoryAttribute, GPUMemVoidAddr, s32);
    void initializeGfxMemoryPool(nn::gfx::MemoryPool*) const;
    int addList(GPUMemBlockBase*);
    void setMemoryPool(void*, u64, detail::MemoryPool*);
    void setMemoryPoolHeap(void*, u64, detail::MemoryPoolHeap*);
    u64 getByteOffset() const;
    /// Returns whether the block is backed by memory, either a buffer of its own or a memory pool
    /// heap.
    bool isValid() const { return mMemoryBuffer != nullptr || mMemoryPoolHeap != nullptr; }
    u64 getMemoryBufferSize() const { return mMemoryBufferSize; }
    u64 getMemoryPoolType() const;

    /// Returns the CPU address of the memory the block is backed by.
    u8* getAlignmentAddress() const {
        return reinterpret_cast<u8*>(
                   nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(mpMemoryPool))) +
               getByteOffset();
    }

    // TODO: the rest of the methods...

private:
    friend class detail::MemoryPoolHeap;
    friend class GPUMemAddrBase;
    friend class perf::GPUTimeStampArray;
    friend class cull::OcclusionQuery;

    void* mMemoryBuffer;
    u64 mMemoryBufferSize;
    detail::MemoryPool* mpMemoryPool;
    detail::MemoryPoolHeap* mMemoryPoolHeap;
    uint8_t mFlags;
    u16 mAttribute;
    GPUMemBlockBase* mpTail;
};

static_assert(sizeof(GPUMemBlockBase) == 0x38);

// TODO
template <typename T>
class GPUMemBlockT : public GPUMemBlockBase {
public:
    ~GPUMemBlockT() override { ; }
};

// TODO
template <typename T>
class GPUMemBlock : public GPUMemBlockT<T> {
public:
    ~GPUMemBlock() override { ; }
};

}  // namespace agl
