#pragma once

#include <basis/seadTypes.h>
#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::detail {

// TODO: this class has not been decompiled yet.
class DynamicUniformBlock {
    SEAD_SINGLETON_DISPOSER(DynamicUniformBlock)

public:
    DynamicUniformBlock();
    virtual ~DynamicUniformBlock();

    void initialize(u64 heap_size, sead::Heap* heap);
};

}  // namespace agl::detail
