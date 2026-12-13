#pragma once

#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class VertexAttributeHolder {
    SEAD_SINGLETON_DISPOSER(VertexAttributeHolder)

public:
    VertexAttributeHolder();
    virtual ~VertexAttributeHolder();

    void initialize(sead::Heap* heap);
};

}  // namespace agl::utl
