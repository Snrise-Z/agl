#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <heap/seadDisposer.h>
#include "utility/aglTextureMemoryAllocator.h"

namespace sead {
class Heap;
}

namespace agl {
class TextureData;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class DynamicTextureAllocator {
    SEAD_SINGLETON_DISPOSER(DynamicTextureAllocator)

public:
    class Context {
    public:
        sead::Buffer<TextureMemoryAllocator> mAllocators;  // 0x0
    };

    DynamicTextureAllocator();
    virtual ~DynamicTextureAllocator();

    void initialize(s32 max_texture_count, u64 texture_alloc_size, u64 heap_size, sead::Heap* heap,
                    sead::Heap* debug_heap);

    void free(const agl::TextureData* texture_data);
};

}  // namespace agl::utl
