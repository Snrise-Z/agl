#include "perf/aglGPUTimeStamp.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/nin/seadGraphicsNvn.h>

#include "common/aglDrawContext.h"

namespace agl::perf {

void GPUTimeStamp::startTop(DrawContext* drawContext) {
    nvnCommandBufferReportCounter(drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                  NVN_COUNTER_TYPE_TIMESTAMP_TOP, mBufferAddress);
}

void GPUTimeStamp::startBottom(DrawContext* drawContext) {
    nvnCommandBufferReportCounter(drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                  NVN_COUNTER_TYPE_TIMESTAMP, mBufferAddress);
}

u64 GPUTimeStamp::get() const {
    const NVNcounterData* counter_data =
        reinterpret_cast<const NVNcounterData*>(mMemAddr.getAlignmentAddress());
    const u64 timestamp = nvnDeviceGetTimestampInNanoseconds(
        sead::GraphicsNvn::instance()->getNvnDevice(), counter_data);
    mMemAddr.invalidateCPUCache(sizeof(NVNcounterData));
    return timestamp;
}

}  // namespace agl::perf
