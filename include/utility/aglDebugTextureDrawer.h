#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <container/seadTList.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include <thread/seadCriticalSection.h>
#include "utility/aglDebugTexture.h"

namespace sead {
class Heap;
class LogicalFrameBuffer;
class Viewport;
}  // namespace sead

namespace agl {
class DrawContext;
}

namespace agl::utl {

/// Manages the pool of debug textures that can be drawn on screen.
class DebugTextureDrawer : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(DebugTextureDrawer)

public:
    DebugTextureDrawer();
    virtual ~DebugTextureDrawer();

    void initialize(sead::Heap* heap);
    void draw(agl::DrawContext* context, const sead::LogicalFrameBuffer& frame_buffer,
              const sead::Viewport& viewport) const;
    void clearEntryTextures();

private:
    u32 mEntryTextureCount = 0;                             // 0x28
    DebugTexture* mEntryTextures = nullptr;                 // 0x30
    sead::TList<DebugTexture*> mFreeTextures;               // 0x38
    sead::TList<DebugTexture*> mUsedTextures;               // 0x50
    sead::FixedPtrArray<DebugTexture*, 16> mDrawnTextures;  // 0x68
    sead::FixedSafeString<128> mNames[128];                 // 0xf8
    bool mDrawEnabled = true;                               // 0x4cf8
    bool mEntryEnabled = true;                              // 0x4cf9
    sead::CriticalSection mCriticalSection0;                // 0x4d00
    sead::CriticalSection mCriticalSection1;                // 0x4d40
    sead::CriticalSection mCriticalSection2;                // 0x4d80
};

static_assert(sizeof(DebugTextureDrawer) == 0x4dc0);

}  // namespace agl::utl
