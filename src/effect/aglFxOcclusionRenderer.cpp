#include "effect/aglFxOcclusionRenderer.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>

namespace agl::fx {

f32 OcclusionRenderer::getOcclusionRate(s32 index) const {
    // The rate was written by the GPU, so the cache line has to be invalidated before it is read.
    const GPUMemAddrBase image_addr(mContexts[index].mTargets[0].mImageMemAddr, 0);
    image_addr.flushCPUCache(sizeof(f32));

    // The original maps the memory pool without checking the address first.
    const GPUMemAddrBase& addr = mContexts[index].mTargets[0].mImageMemAddr;
    u8* image = reinterpret_cast<u8*>(
        nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(addr.getVoidAddr().mMemoryPool)));
    image += addr.getVoidAddr().mAlignmentAddr;
    return *reinterpret_cast<const f32*>(image);
}

f32 OcclusionRenderer::getCoreOcclusionRate(s32 index) const {
    // The core rate is the second component of the target image.
    const u8* image = mContexts[index].mTargets[0].mImageMemAddr.getAlignmentAddress();
    const GPUMemAddrBase core_addr(mContexts[index].mTargets[0].mImageMemAddr, sizeof(f32));
    core_addr.flushCPUCache(sizeof(f32));

    return *reinterpret_cast<const f32*>(image + sizeof(f32));
}

}  // namespace agl::fx
