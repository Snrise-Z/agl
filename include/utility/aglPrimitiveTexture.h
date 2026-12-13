#pragma once

#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class PrimitiveTexture {
    SEAD_SINGLETON_DISPOSER(PrimitiveTexture)

public:
    PrimitiveTexture();
    virtual ~PrimitiveTexture();

    void initialize(sead::Heap* heap);
};

}  // namespace agl::utl
