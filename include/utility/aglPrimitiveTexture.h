#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"

namespace sead {
class Heap;
}

namespace agl::utl {

/// Holds a small set of one-pixel/mip debug textures that the renderer and the debug tools sample
/// from. The textures are created once at start-up.
class PrimitiveTexture : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(PrimitiveTexture)

public:
    static const s32 cTextureNum = 26;

    PrimitiveTexture();
    virtual ~PrimitiveTexture();

    void initialize(sead::Heap* heap);
    void entryDebugPage();

    TextureSampler* getTextureSampler(s32 index) const { return mTextureSamplers[index]; }

private:
    TextureSampler* mTextureSamplers[cTextureNum];  // 0x28
    DebugTexturePage mDebugTexturePage;             // 0xf8
};
static_assert(sizeof(PrimitiveTexture) == 0x338);

}  // namespace agl::utl
