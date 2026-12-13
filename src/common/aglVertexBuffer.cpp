#include "common/aglVertexBuffer.h"

#include <nn/gfx/gfx_Buffer.h>
#include <nn/gfx/gfx_BufferInfo.h>
#include <nn/gfx/gfx_Enum.h>
#include <nn/gfx/gfx_MemoryPool.h>
#include "driver/aglGraphicsDriverMgr.h"

namespace agl {

void initGfxBufferFromVertexBuffer(nn::gfx::Buffer* buffer, const VertexBuffer& vertex_buffer) {
    GPUMemBlockBase* mem_block = vertex_buffer.getMemAddr().getMemoryBlock();

    nn::gfx::BufferInfo info;
    info.SetGpuAccessFlags(nn::gfx::GpuAccess_VertexBuffer);
    info.SetSize(vertex_buffer.getSize());

    nn::gfx::MemoryPool memory_pool;
    mem_block->initializeGfxMemoryPool(&memory_pool);

    buffer->Initialize(driver::GraphicsDriverMgr::instance()->getDevice(), info, &memory_pool,
                       mem_block->getByteOffset(), mem_block->getMemoryBufferSize());
}

}  // namespace agl
