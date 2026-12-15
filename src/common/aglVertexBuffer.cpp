#include "common/aglVertexBuffer.h"

#include <nn/gfx/gfx_Buffer.h>
#include <nn/gfx/gfx_BufferInfo.h>
#include <nn/gfx/gfx_Enum.h>
#include <nn/gfx/gfx_MemoryPool.h>
#include <nvn/nvn.h>
#include "driver/aglGraphicsDriverMgr.h"

namespace agl {

VertexBuffer::VertexBuffer() : mStride(0), mVertexNum(0), mSize(0) {}

VertexBuffer::~VertexBuffer() {
    if (mMemAddr.isValid()) {
        nvnBufferFinalize(&mBufferObj);

        for (s32 i = 0; i < cStreamNum; i++)
            mStreams[i].mEnable = false;

        mMemAddr.invalidate();
        mStride = 0;
        mVertexNum = 0;
        mSize = 0;
    }
}

// NON_MATCHING: identical logic; the original copies the source address as three 8-byte words,
// while the alignment word is stored as four bytes here, and the address copy and CPU cache flush
// are scheduled differently.
void VertexBuffer::setUpBuffer(ConstGPUMemVoidAddr addr, u64 stride, u64 size) {
    if (mMemAddr.isValid()) {
        nvnBufferFinalize(&mBufferObj);

        for (s32 i = 0; i < cStreamNum; i++)
            mStreams[i].mEnable = false;

        mMemAddr.invalidate();
        mStride = 0;
        mVertexNum = 0;
        mSize = 0;
    }

    // ConstGPUMemVoidAddr and GPUMemAddrBase describe the same address.
    mMemAddr.mMemoryBlock = reinterpret_cast<GPUMemBlockBase*>(addr.mAddress);
    mMemAddr.mAlignmentAddr = static_cast<int>(addr.mAlignmentAddr);
    mMemAddr.mMemoryPool = static_cast<detail::MemoryPool*>(addr.mMemoryPool);

    mStride = static_cast<u32>(stride);
    if (mStride != 0) {
        mVertexNum = static_cast<u32>(size / stride);
        mSize = static_cast<u32>(mVertexNum * stride);
    } else {
        mVertexNum = 1;
        mSize = static_cast<u32>(size);
    }

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(mMemAddr.mMemoryPool),
                               static_cast<ptrdiff_t>(static_cast<u32>(mMemAddr.mAlignmentAddr)),
                               mSize);
    nvnBufferInitialize(&mBufferObj, &builder);

    flushCPUCache(0, mSize);
}

void VertexBuffer::setUpStream(s32 streamIdx, VertexStreamFormat format, u64 offset,
                               bool instanced) {
    const s32 index = static_cast<u32>(streamIdx) < cStreamNum ? streamIdx : 0;

    VertexStream& stream = mStreams[index];
    stream.mFormat = format;
    stream.mOffset = static_cast<u32>(offset);
    stream.mEnable = true;
    stream.mInstanced = instanced;
}

// NON_MATCHING: identical logic; the original copies the source address as three 8-byte words,
// while the alignment word is stored as four bytes here.
void VertexBuffer::setBufferPtr(ConstGPUMemVoidAddr addr, u32 size) {
    mMemAddr.mMemoryBlock = reinterpret_cast<GPUMemBlockBase*>(addr.mAddress);
    mMemAddr.mAlignmentAddr = static_cast<int>(addr.mAlignmentAddr);
    mMemAddr.mMemoryPool = static_cast<detail::MemoryPool*>(addr.mMemoryPool);
    mSize = size;

    nvnBufferFinalize(&mBufferObj);

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(mMemAddr.mMemoryPool),
                               static_cast<ptrdiff_t>(static_cast<u32>(mMemAddr.mAlignmentAddr)),
                               mSize);
    nvnBufferInitialize(&mBufferObj, &builder);
}

// NON_MATCHING: identical logic; the temporary address is loaded and stored in a different
// instruction order.
void VertexBuffer::flushCPUCache(u32 offset, u64 size) const {
    GPUMemAddrBase addr(mMemAddr, static_cast<int>(offset));
    addr.flushCPUCache(size);
}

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
