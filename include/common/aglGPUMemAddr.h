#pragma once

#include <nn/gfx/gfx_Types.h>
#include <nvn/nvn_FuncPtrInline.h>
#include "common/aglGPUMemBlock.h"
#include "detail/aglMemoryPoolHeap.h"

namespace sead {
class Heap;
}

namespace agl {
class UniformBlock;

namespace detail {
class PrivateResource;
}  // namespace detail

namespace utl {
class TextureMemoryAllocator;
}  // namespace utl

class GPUMemAddrBase {
public:
    GPUMemAddrBase() = default;
    GPUMemAddrBase(const GPUMemVoidAddr& addr)
        : mMemoryPool(reinterpret_cast<detail::MemoryPool*>(addr.mMemoryPool)),
          mAlignmentAddr(static_cast<int>(addr.mAlignmentAddr)),
          mMemoryBlock(reinterpret_cast<GPUMemBlockBase*>(addr.mAddress)) {}
    GPUMemAddrBase(const GPUMemAddrBase& other, int alignmentOffset)
        : mMemoryPool(other.mMemoryPool), mAlignmentAddr(other.mAlignmentAddr + alignmentOffset),
          mMemoryBlock(other.mMemoryBlock) {}
    GPUMemAddrBase(const GPUMemBlockBase& memBlock, u64 offset);

    u32 verify_() const;
    void deleteGPUMemBlock() const;
    void invalidate();

    u8* getAlignmentAddress() const {
        void* addr = mMemoryPool;
        if (addr != nullptr)
            addr = nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(addr));

        return reinterpret_cast<u8*>(addr) + static_cast<u32>(mAlignmentAddr);
    }

    void setByteOffsetByPtr(void* ptr);
    void roundUp(int addr);
    void flushCPUCache(u64) const;
    void invalidateCPUCache(u64) const;

    bool isValid() const { return mMemoryPool != nullptr; }
    GPUMemBlockBase* getMemoryBlock() const { return mMemoryBlock; }

    bool operator==(const GPUMemAddrBase& other) const {
        return mMemoryPool == other.mMemoryPool && mAlignmentAddr == other.mAlignmentAddr &&
               mMemoryBlock == other.mMemoryBlock;
    }
    bool operator!=(const GPUMemAddrBase& other) const { return !operator==(other); }

    GPUMemVoidAddr getVoidAddr() const {
        return {mMemoryPool, static_cast<u32>(mAlignmentAddr), reinterpret_cast<u64>(mMemoryBlock)};
    }

private:
    // UniformBlock, DisplayList and VertexBuffer fill the address in directly from a
    // GPUMemVoidAddr.
    friend class UniformBlock;
    friend class DisplayList;
    friend class VertexBuffer;
    friend class IndexStream;
    friend class detail::PrivateResource;
    friend class utl::TextureMemoryAllocator;

    detail::MemoryPool* mMemoryPool = nullptr;
    int mAlignmentAddr = 0;
    GPUMemBlockBase* mMemoryBlock = nullptr;
};

template <typename T>
class GPUMemAddr : public GPUMemAddrBase {
public:
    GPUMemAddr() = default;
    GPUMemAddr(const GPUMemBlockBase& memBlock, u64 offset) : GPUMemAddrBase(memBlock, offset) {}
};
}  // namespace agl
