#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include "common/aglGPUMemBlock.h"

namespace sead {
class Heap;
}

namespace agl::detail {

class DynamicUniformBlock : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(DynamicUniformBlock)

public:
    DynamicUniformBlock();
    virtual ~DynamicUniformBlock();

    void initialize(u64 heap_size, sead::Heap* heap);

    GPUMemBlockBase& getRegisterUniformBlock() { return mRegisterUniformBlock; }
    NVNbufferAddress getRegisterUniformBlockAddress() const { return mRegisterUniformBlockAddress; }

private:
    GPUMemBlock<u8> mRegisterUniformBlock;          // 0x28
    NVNbuffer mRegisterUniformBlockBuffer;          // 0x60
    NVNbufferAddress mRegisterUniformBlockAddress;  // 0x90
};

static_assert(sizeof(DynamicUniformBlock) == 0x98, "DynamicUniformBlock size mismatch");

}  // namespace agl::detail
