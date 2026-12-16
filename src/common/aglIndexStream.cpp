#include "KingSystem/Graphics/aglIndexStream.h"

#include <nvn/nvn_FuncPtrInline.h>
#include "driver/aglGraphicsDriverMgr.h"

namespace agl {

IndexStream::IndexStream()
    : mFormat(cIndexStreamFormat_U16), mDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLES), mNumIndices(0),
      mIndexSize(0) {}

IndexStream::~IndexStream() {
    if (mMemAddr.isValid()) {
        nvnBufferFinalize(&mBufferObj);

        mMemAddr.invalidate();
        mNumIndices = 0;
        mIndexSize = 0;
    }
}

// NON_MATCHING: identical logic; the original copies the source address as three 8-byte words
// while the alignment word is stored as four bytes here, and the register allocation, the index
// count and size multiply and the temporary address used for the cache flush differ.
void IndexStream::setUpStream_(ConstGPUMemVoidAddr addr, IndexStreamFormat format, u32 numIndices) {
    if (mMemAddr.isValid()) {
        nvnBufferFinalize(&mBufferObj);

        mMemAddr.invalidate();
        mNumIndices = 0;
        mIndexSize = 0;
    }

    // ConstGPUMemVoidAddr and GPUMemAddrBase describe the same address.
    mMemAddr.mMemoryBlock = reinterpret_cast<GPUMemBlockBase*>(addr.mAddress);
    mMemAddr.mAlignmentAddr = static_cast<int>(addr.mAlignmentAddr);
    mMemAddr.mMemoryPool = static_cast<detail::MemoryPool*>(addr.mMemoryPool);

    mFormat = format;
    mIndexSize = format == cIndexStreamFormat_U16 ? 2 : 4;
    mNumIndices = numIndices;

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(mMemAddr.mMemoryPool),
                               static_cast<ptrdiff_t>(static_cast<u32>(mMemAddr.mAlignmentAddr)),
                               static_cast<ptrdiff_t>(mNumIndices * mIndexSize));
    nvnBufferInitialize(&mBufferObj, &builder);

    flushCPUCache(0, numIndices);
}

// NON_MATCHING: identical logic; the temporary address used for the flush is loaded and stored
// in a different instruction order.
void IndexStream::flushCPUCache(u32 start, u32 count) const {
    const u32 size = mIndexSize * count;
    GPUMemAddrBase addr(mMemAddr, static_cast<int>(mIndexSize * start));
    addr.flushCPUCache(size);
}

}  // namespace agl
