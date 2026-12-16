#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include "common/aglGPUMemAddr.h"

namespace agl {

class DrawContext;

namespace perf {

// A GPU time stamp: the counter data of one NVN counter report inside the NVN buffer of a
// GPUTimeStampArray.
class GPUTimeStamp {
public:
    GPUTimeStamp() = default;
    // The counter data is owned by the GPUTimeStampArray that contains the time stamp.
    ~GPUTimeStamp() {}

    // Reports the top / bottom GPU counter to this time stamp's counter data.
    void startTop(DrawContext* drawContext);
    void startBottom(DrawContext* drawContext);

    // Converts the counter data that the GPU reported to nanoseconds.
    u64 get() const;

private:
    friend class GPUTimeStampArray;

    // GPU address of the counter data the counter report writes to.
    NVNbufferAddress mBufferAddress;  // 0x00
    // Location of the same counter data in GPU memory, read by get().
    GPUMemAddrBase mMemAddr;  // 0x08
};
static_assert(sizeof(GPUTimeStamp) == 0x20);

}  // namespace perf
}  // namespace agl
