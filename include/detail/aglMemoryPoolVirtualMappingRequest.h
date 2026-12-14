#pragma once

#include <basis/seadTypes.h>

namespace agl::detail {

class MemoryPool;

// The nvn headers declare NVNmappingRequest as an opaque byte, but the driver expects this layout.
struct MemoryPoolVirtualMappingRequest {
    const MemoryPool* memoryPool;  // 0x0
    void* virtualAddress;          // 0x8
    u64 offset;                    // 0x10
    u64 size;                      // 0x18
    s32 alignment;                 // 0x20
};

}  // namespace agl::detail
