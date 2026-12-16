#pragma once

#include <basis/seadTypes.h>

namespace agl {

enum class MemoryAttribute : u32 {
    Default = 0,
    // Used for display list command memory.
    CommandMemory = 1 << 0,
    CpuUncached = 1 << 1,
    CompressibleMemory = 1 << 2,
    CpuCached = 1 << 3,
    // Uncached for both the CPU and the GPU.
    CpuGpuUncached = 1 << 4,
    // PHYSICAL, no CPU and GPU access.
    MemoryReserved = 1 << 7,
    GpuCached = 1 << 8,

    // TODO: More?
};

struct GPUMemVoidAddr {
    void* mMemoryPool;   // 0x0
    u32 mAlignmentAddr;  // 0x8
    u64 mAddress;

    bool isValid() const { return mMemoryPool != nullptr; }
    u64 getGPUMemBlock() const { return mAddress; }
};

// Read-only variant of GPUMemVoidAddr, used to pass a GPU address to functions that only read
// from the memory it points at.
struct ConstGPUMemVoidAddr {
    ConstGPUMemVoidAddr() = default;
    ConstGPUMemVoidAddr(const GPUMemVoidAddr& addr)
        : mMemoryPool(addr.mMemoryPool), mAlignmentAddr(addr.mAlignmentAddr),
          mAddress(addr.mAddress) {}

    void* mMemoryPool;   // 0x0
    u32 mAlignmentAddr;  // 0x8
    u64 mAddress;

    bool isValid() const { return mMemoryPool != nullptr; }
    u64 getGPUMemBlock() const { return mAddress; }
};

}  // namespace agl
