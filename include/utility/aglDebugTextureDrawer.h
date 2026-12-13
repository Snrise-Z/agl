#pragma once

#include <heap/seadDisposer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class DebugTextureDrawer {
    SEAD_SINGLETON_DISPOSER(DebugTextureDrawer)

public:
    DebugTextureDrawer();
    virtual ~DebugTextureDrawer();

    void initialize(sead::Heap* heap);
};

}  // namespace agl::utl
