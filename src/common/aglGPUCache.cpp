#include "common/aglGPUCache.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "common/aglDrawContext.h"

namespace agl {

void GPUCache::invalidateAll(DrawContext* drawContext) {
    nvnCommandBufferBarrier(
        drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        NVN_BARRIER_ORDER_PRIMITIVES_BIT | NVN_BARRIER_ORDER_FRAGMENTS_BIT |
            NVN_BARRIER_ORDER_FRAGMENTS_TILED_BIT | NVN_BARRIER_ORDER_INDIRECT_DATA_BIT |
            NVN_BARRIER_INVALIDATE_TEXTURE_BIT | NVN_BARRIER_INVALIDATE_SHADER_BIT |
            NVN_BARRIER_INVALIDATE_TEXTURE_DESCRIPTOR_BIT | NVN_BARRIER_INVALIDATE_ZCULL_BIT);
}

}  // namespace agl
