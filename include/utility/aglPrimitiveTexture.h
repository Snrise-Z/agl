#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"

namespace sead {
class Heap;
}

namespace agl::utl {

// TODO: this class has not been decompiled yet.
class PrimitiveTexture : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(PrimitiveTexture)

public:
    PrimitiveTexture();
    virtual ~PrimitiveTexture();

    void initialize(sead::Heap* heap);
    void entryDebugPage();

private:
    // The real type of the texture address table has not been decompiled yet; only its size is
    // known from the constructor.
    u8 mTextureAddrs[0xd0];              // 0x28
    DebugTexturePage mDebugTexturePage;  // 0xf8
};
static_assert(sizeof(PrimitiveTexture) == 0x338);

}  // namespace agl::utl
