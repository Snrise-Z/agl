#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class PrimitiveShape : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(PrimitiveShape)

public:
    PrimitiveShape();
    virtual ~PrimitiveShape();

    void initialize(sead::Heap* heap);

private:
    // The real members (GPUMemBlocks, VertexBuffers, ...) have not been decompiled yet; only the
    // total size is known from the allocation in createInstance.
    u8 _28[0x31d0];  // 0x28
};
static_assert(sizeof(PrimitiveShape) == 0x31f8);

}  // namespace agl::utl
