#include "perf/aglGPUTimeStampArray.h"

#include <basis/seadNew.h>
#include <basis/seadRawPrint.h>
#include "common/aglGPUCommon.hpp"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl::perf {

// Alignment of the NVN buffer that holds the counter data.
static const s32 cAlignment = 0x10;

// NON_MATCHING: identical initialisation; the original stores the vtable pointer between the
// stores of the first slot while here it is stored after all slots.
GPUTimeStampArray::GPUTimeStampArray() {}

GPUTimeStampArray::~GPUTimeStampArray() {
    for (s32 i = 0; i < cSlotNum; i++) {
        TimeStampSlot& slot = mSlots[i];
        if (slot.mTimeStamps != nullptr) {
            delete[] slot.mTimeStamps;
            slot.mTimeStamps = nullptr;
            slot.mNum = 0;
        }
    }

    nvnBufferFinalize(&mBufferObj);
}

// NON_MATCHING: identical logic; the original keeps the trip count of the fill loop and the offset
// of the counter data it walks in separate induction variables, while here the loop keeps the time
// stamp index and re-reads the slot count, so the loop entry check and the element address
// computation are emitted differently. Register allocation, the store schedule of the time stamp
// fields and the spill slots also differ.
void GPUTimeStampArray::allocBuffer(s32 num, sead::Heap* heap) {
    mMemBlock.allocBuffer_(static_cast<u64>(num * cSlotNum) * sizeof(NVNcounterData), heap,
                           cAlignment, MemoryAttribute::CpuGpuUncached);

    GPUMemAddrBase addr(mMemBlock, 0);
    SEAD_ASSERT(addr.isValid());

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(mMemBlock.mpMemoryPool),
                               static_cast<ptrdiff_t>(mMemBlock.getByteOffset()),
                               mMemBlock.getMemoryBufferSize());
    nvnBufferInitialize(&mBufferObj, &builder);

    s32 offset = 0;
    for (s32 i = 0; i < cSlotNum; i++) {
        TimeStampSlot& slot = mSlots[i];

        if (num >= 1) {
            GPUTimeStamp* newTimeStamps = new (heap, 8, std::nothrow) GPUTimeStamp[num];
            if (newTimeStamps != nullptr) {
                slot.mNum = num;
                slot.mTimeStamps = newTimeStamps;
            }
        }

        if (slot.mNum == 0)
            continue;

        GPUTimeStamp* timeStamps = slot.mTimeStamps;
        const s32 numTimeStamps = slot.mNum;
        for (s32 j = 0; j < numTimeStamps; j++) {
            const u64 byteOffset = static_cast<u64>(offset + j) * sizeof(NVNcounterData);
            GPUMemAddrBase timeStampAddr(mMemBlock, byteOffset);

            timeStamps[j].mBufferAddress = nvnBufferGetAddress(&mBufferObj) + byteOffset;
            timeStamps[j].mMemAddr = timeStampAddr;
        }

        offset += slot.mNum;
    }
}

}  // namespace agl::perf
