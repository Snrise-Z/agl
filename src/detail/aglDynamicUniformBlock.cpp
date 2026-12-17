#include "detail/aglDynamicUniformBlock.h"

#include <nvn/nvn_FuncPtrInline.h>
#include "common/aglGPUMemAddr.h"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl::detail {

SEAD_SINGLETON_DISPOSER_IMPL(DynamicUniformBlock)

DynamicUniformBlock::DynamicUniformBlock() {}

DynamicUniformBlock::~DynamicUniformBlock() {
    nvnBufferFinalize(&mRegisterUniformBlockBuffer);
}

void DynamicUniformBlock::initialize(u64 heap_size, sead::Heap* heap) {
    mRegisterUniformBlock.allocBuffer_(0x10000, heap, 0x100, MemoryAttribute::CpuUncached);

    const GPUMemVoidAddr addr = GPUMemAddrBase(mRegisterUniformBlock, 0).getVoidAddr();

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(addr.mMemoryPool),
                               static_cast<ptrdiff_t>(addr.mAlignmentAddr),
                               static_cast<ptrdiff_t>(mRegisterUniformBlock.getMemoryBufferSize()));
    nvnBufferInitialize(&mRegisterUniformBlockBuffer, &builder);

    mRegisterUniformBlockAddress = nvnBufferGetAddress(&mRegisterUniformBlockBuffer);
}

}  // namespace agl::detail
