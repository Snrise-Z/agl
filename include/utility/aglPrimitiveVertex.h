#pragma once

#include <heap/seadDisposer.h>
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "common/aglGPUMemBlock.h"

namespace sead {
class Heap;
}

namespace agl::utl {

class PrimitiveVertex {
    SEAD_SINGLETON_DISPOSER(PrimitiveVertex)

public:
    PrimitiveVertex();
    virtual ~PrimitiveVertex();

    void initialize(sead::Heap* heap);

private:
    VertexBuffer mVertexBuffers[3];    // 0x28
    GPUMemBlock<u8> mGPUMemBlocks[3];  // 0x388
};

}  // namespace agl::utl
