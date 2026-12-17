#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "perf/aglGPUTimeStamp.h"

namespace sead {
class Heap;
}

namespace agl {

namespace fctr {
class GPUStressChecker;
}

namespace perf {

// Holds three arrays of GPU time stamps that share one NVN buffer of counter data. The caller
// reports the counters of the arrays and reads back the recorded time stamps.
class GPUTimeStampArray {
public:
    // NON_MATCHING: identical initialisation; the original stores the vtable pointer between the
    // stores of the first slot while here it is stored after all slots. The defaulted (not
    // user-provided) constructor makes value-initialisation zero the object before the constructor
    // runs, which is what emits the memset in GPUStressChecker::initialize; noinline keeps the
    // constructor call out of line instead of inlining it into initialize.
    __attribute__((noinline)) GPUTimeStampArray() = default;
    virtual ~GPUTimeStampArray();

    // Prepares the NVN buffer for num counter data per slot. num < 1 keeps the arrays that were
    // allocated by a previous call and only points their time stamps at the new buffer.
    void allocBuffer(s32 num, sead::Heap* heap);

private:
    friend class fctr::GPUStressChecker;

    static const s32 cSlotNum = 3;

    // One slot of GPU time stamps: the number of time stamps and the array holding them.
    struct TimeStampSlot {
        s32 mNum = 0;                         // 0x0
        GPUTimeStamp* mTimeStamps = nullptr;  // 0x8
        u32 _10 = 0;                          // 0x10, never read
    };
    static_assert(sizeof(TimeStampSlot) == 0x18);

    TimeStampSlot mSlots[cSlotNum];  // 0x08

    GPUMemBlock<NVNcounterData> mMemBlock;  // 0x50
    NVNbuffer mBufferObj;                   // 0x88

    // Bit mask of the counters the caller has reported: bit 0 for the start, bit 1 for the end.
    u32 mReportedMask;  // 0xb8
};
KSYS_CHECK_SIZE_NX150(GPUTimeStampArray, 0xc0);

}  // namespace perf
}  // namespace agl
