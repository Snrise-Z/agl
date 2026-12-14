#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been fully decompiled yet.
class DebugTextureDrawer : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(DebugTextureDrawer)

public:
    DebugTextureDrawer();
    virtual ~DebugTextureDrawer();

    void initialize(sead::Heap* heap);

private:
    // The real members have not been decompiled yet; only the total size is known from the
    // allocation in createInstance.
    u8 _28[0x4d98];  // 0x28
};
static_assert(sizeof(DebugTextureDrawer) == 0x4dc0);

}  // namespace agl::utl
