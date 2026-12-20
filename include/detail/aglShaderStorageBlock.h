#pragma once

#include "detail/aglUniformBlock.h"

namespace agl {

class ShaderStorageBlock : public UniformBlock {
public:
    ShaderStorageBlock();
    virtual ~ShaderStorageBlock();

    void invalidateGPUCache(DrawContext*, s32) const override;

protected:
    u32 getStrideArray_(u8 type) const override;
    u32 getBlockAlignment_() const override;
    u32 getBlockSizeMax_() const override;
    void verifyStructSize_(u32 size) const override;
    void bindBufferNVN_(NVNcommandBuffer*, NVNshaderStage, s32, u64, u64) const override;

private:
    // Selects the array stride table used by getStrideArray_: the uniform block layout or the
    // packed shader storage layout used by this class.
    enum BlockType {
        BlockType_Uniform = 0,
        BlockType_ShaderStorage = 1,
    };

    s32 mBlockType;       // 0x78
    u32 mBlockAlignment;  // 0x7c
};
#ifdef SWITCH
static_assert(sizeof(ShaderStorageBlock) == 0x80, "agl::ShaderStorageBlock size mismatch");
#endif

}  // namespace agl
