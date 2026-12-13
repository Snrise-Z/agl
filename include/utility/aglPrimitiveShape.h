#pragma once

#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class PrimitiveShape {
    SEAD_SINGLETON_DISPOSER(PrimitiveShape)

public:
    PrimitiveShape();
    virtual ~PrimitiveShape();

    void initialize(sead::Heap* heap);
};

}  // namespace agl::utl
