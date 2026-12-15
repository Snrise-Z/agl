#include "common/aglGPUMemAddr.h"

#include "common/aglGPUMemBlock.h"

namespace agl {

GPUMemAddrBase::GPUMemAddrBase(const GPUMemBlockBase& memBlock, u64 offset)
    : mMemoryPool(nullptr), mAlignmentAddr(static_cast<int>(offset)),
      mMemoryBlock(const_cast<GPUMemBlockBase*>(&memBlock)) {
    mMemoryPool = reinterpret_cast<detail::MemoryPool*>(memBlock.mpMemoryPool);
    mAlignmentAddr = static_cast<int>(memBlock.getByteOffset()) + static_cast<int>(offset);
    // The byte offset is read a second time once the block is known to be backed by a buffer; the
    // result is not used.
    if (mMemoryBlock != nullptr && mMemoryBlock->getMemoryBufferSize() != 0)
        mMemoryBlock->getByteOffset();
}

void GPUMemAddrBase::invalidate() {
    mMemoryPool = nullptr;
    mAlignmentAddr = 0;
    mMemoryBlock = nullptr;
}

void GPUMemAddrBase::deleteGPUMemBlock() const {
    delete mMemoryBlock;
}

void GPUMemAddrBase::setByteOffsetByPtr(void* ptr) {
    void* addr = mMemoryPool;
    if (addr != nullptr)
        addr = nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(addr));

    mAlignmentAddr = static_cast<int>(static_cast<u8*>(ptr) - static_cast<u8*>(addr));
}

void GPUMemAddrBase::roundUp(int alignment) {
    mAlignmentAddr = (mAlignmentAddr + alignment - 1) & -alignment;
}

void GPUMemAddrBase::flushCPUCache(u64 size) const {
    if (mMemoryPool == nullptr ||
        (nvnMemoryPoolGetFlags(reinterpret_cast<const NVNmemoryPool*>(mMemoryPool)) &
         NVN_MEMORY_POOL_FLAGS_CPU_CACHED) == 0)
        return;

    nvnMemoryPoolFlushMappedRange(reinterpret_cast<const NVNmemoryPool*>(mMemoryPool),
                                  static_cast<u32>(mAlignmentAddr), size);
}

void GPUMemAddrBase::invalidateCPUCache(u64 size) const {
    if (mMemoryPool == nullptr ||
        (nvnMemoryPoolGetFlags(reinterpret_cast<const NVNmemoryPool*>(mMemoryPool)) &
         NVN_MEMORY_POOL_FLAGS_CPU_CACHED) == 0)
        return;

    nvnMemoryPoolInvalidateMappedRange(reinterpret_cast<const NVNmemoryPool*>(mMemoryPool),
                                       static_cast<u32>(mAlignmentAddr), size);
}

}  // namespace agl
