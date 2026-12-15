#pragma once

#include "detail/aglUniformBlock.h"

namespace agl {

class ShaderStorageBlock : public UniformBlock {
public:
    ShaderStorageBlock();
    virtual ~ShaderStorageBlock();

protected:
    void invalidateGPUCache(DrawContext*, s32) const override;
    u32 getStrideArray_(u8 type) const override;
    u32 getBlockAlignment_() const override;
    u32 getBlockSizeMax_() const override;
    void verifyStructSize_(u32 size) const override;
    void bindBufferNVN_(NVNcommandBuffer*, NVNshaderStage, s32, u64, u64) const override;
};

}  // namespace agl
