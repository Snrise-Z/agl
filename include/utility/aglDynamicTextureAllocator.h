#pragma once

#include <basis/seadTypes.h>
#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class DynamicTextureAllocator {
    SEAD_SINGLETON_DISPOSER(DynamicTextureAllocator)

public:
    DynamicTextureAllocator();
    virtual ~DynamicTextureAllocator();

    void initialize(s32 max_texture_count, u64 texture_alloc_size, u64 heap_size, sead::Heap* heap,
                    sead::Heap* debug_heap);
};

}  // namespace agl::utl
