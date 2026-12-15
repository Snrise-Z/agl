#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include <heap/seadDisposer.h>
#include "common/aglGPUMemBlock.h"

namespace sead {
class Heap;
}

namespace agl::detail {

// TODO: the rest of this class has not been decompiled yet.
class DynamicUniformBlock {
    SEAD_SINGLETON_DISPOSER(DynamicUniformBlock)

public:
    DynamicUniformBlock();
    virtual ~DynamicUniformBlock();

    void initialize(u64 heap_size, sead::Heap* heap);

    GPUMemBlockBase& getRegisterUniformBlock() { return mRegisterUniformBlock; }
    NVNbufferAddress getRegisterUniformBlockAddress() const { return mRegisterUniformBlockAddress; }

private:
    GPUMemBlockBase mRegisterUniformBlock;          // 0x28
    NVNbuffer mRegisterUniformBlockBuffer;          // 0x60
    NVNbufferAddress mRegisterUniformBlockAddress;  // 0x90
};

}  // namespace agl::detail
