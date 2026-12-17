#include "KingSystem/Graphics/aglOcclusionQuery.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>
#include "common/aglGPUMemAddr.h"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl::cull {

OcclusionQuery::OcclusionQuery() : mCounterIndex(0), mValidMask(0) {}

OcclusionQuery::~OcclusionQuery() {
    nvnBufferFinalize(&mBuffer);
}

void OcclusionQuery::calcGPU(UniformBlock*, s32) const {}

bool OcclusionQuery::isInside_(const sead::Vector3f&) const {
    return false;
}

void OcclusionQuery::loadTypeData(DrawContext*, const UniformBlock&) const {}

void OcclusionQuery::drawIndexStream(DrawContext*, s32, const UniformBlock&, s32) const {}

// NON_MATCHING: identical logic; the temporary address and the buffer builder are assigned separate
// stack slots instead of the builder reusing the address's slot after it is no longer needed.
void OcclusionQuery::initialize(sead::Heap* heap) {
    mQueryBlock.allocBuffer_(0x60, heap, 0x10, MemoryAttribute::CpuGpuUncached);

    GPUMemAddrBase addr(mQueryBlock, 0);
    memset(mQueryBlock.mMemoryBuffer, 0, mQueryBlock.mMemoryBufferSize);
    addr.flushCPUCache(mQueryBlock.mMemoryBufferSize);

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(mQueryBlock.mpMemoryPool),
                               static_cast<ptrdiff_t>(mQueryBlock.getByteOffset()),
                               static_cast<ptrdiff_t>(mQueryBlock.getMemoryBufferSize()));
    nvnBufferInitialize(&mBuffer, &builder);
}

// NON_MATCHING: identical logic; the query offset is sign-extended with an extra instruction and
// the temporary address used for the second cache invalidate is rebuilt instead of reused.
bool OcclusionQuery::getZPassCount(u64* out, s32 index) const {
    GPUMemAddrBase addr(mQueryBlock, index << 5);
    addr.invalidateCPUCache(0x10);
    *out = *reinterpret_cast<const u64*>(mQueryBlock.getAlignmentAddress() + (index << 5));
    addr.invalidateCPUCache(0x10);
    return *out != 0;
}

}  // namespace agl::cull
