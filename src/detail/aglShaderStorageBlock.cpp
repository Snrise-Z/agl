#include "detail/aglShaderStorageBlock.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "driver/aglNVNMgr.h"

namespace agl {

namespace {

// Array strides, in 32-bit units, used by the packed shader storage block layout. Indexed by
// UniformBlock::Type.
const u8 cStrideArray[] = {1, 1, 1, 1, 2, 4, 4, 4, 4, 8, 8, 12, 12, 12, 16, 16, 16, 0};

}  // namespace

ShaderStorageBlock::ShaderStorageBlock()
    : mBlockType(BlockType_ShaderStorage), mBlockAlignment(0x20) {}

ShaderStorageBlock::~ShaderStorageBlock() {}

void ShaderStorageBlock::invalidateGPUCache(DrawContext* draw_context, s32) const {
    driver::NVNMgr::instance()->nvnCommandBufferBarrier(draw_context,
                                                        driver::NVNMgr::Barrier_Shader);
}

// NON_MATCHING: identical logic; the two block types are tested in the opposite order.
u32 ShaderStorageBlock::getStrideArray_(u8 type) const {
    if (mBlockType == BlockType_ShaderStorage)
        return cStrideArray[type];
    else if (mBlockType == BlockType_Uniform)
        return UniformBlock::getStrideArray_(type);
    else
        return 0;
}

u32 ShaderStorageBlock::getBlockAlignment_() const {
    return mBlockAlignment;
}

u32 ShaderStorageBlock::getBlockSizeMax_() const {
    return 0x7fffffff;
}

void ShaderStorageBlock::verifyStructSize_(u32) const {}

void ShaderStorageBlock::bindBufferNVN_(NVNcommandBuffer* command_buffer, NVNshaderStage stage,
                                        s32 location, u64 addr, u64 size) const {
    nvnCommandBufferBindStorageBuffer(command_buffer, stage, location, addr, size);
}

}  // namespace agl
