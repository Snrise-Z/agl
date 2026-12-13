#pragma once

#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class PrimitiveVertex {
    SEAD_SINGLETON_DISPOSER(PrimitiveVertex)

public:
    PrimitiveVertex();
    virtual ~PrimitiveVertex();

    void initialize(sead::Heap* heap);
};

}  // namespace agl::utl
