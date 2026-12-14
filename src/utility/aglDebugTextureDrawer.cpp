#include "utility/aglDebugTextureDrawer.h"

#include <basis/seadNew.h>
#include "utility/aglPrimitiveTexture.h"

namespace agl::utl {

SEAD_SINGLETON_DISPOSER_IMPL(DebugTextureDrawer)

DebugTextureDrawer::DebugTextureDrawer() {}

DebugTextureDrawer::~DebugTextureDrawer() {
    if (mEntryTextures) {
        delete[] mEntryTextures;
        mEntryTextures = nullptr;
        mEntryTextureCount = 0;
    }
}

// NON_MATCHING: the compiler rotates the loop so that the counter is tested against the bound
// minus one and advanced in a separate block, and it keeps the entry byte offset in an extra
// callee-saved register. The iteration count and the resulting list are identical.
void DebugTextureDrawer::initialize(sead::Heap* heap) {
    if (mEntryTextures) {
        delete[] mEntryTextures;
        mEntryTextures = nullptr;
        mEntryTextureCount = 0;
    }

    if (!heap)
        return;

    mEntryTextures = new (heap, 8, std::nothrow) DebugTexture[128];
    if (mEntryTextures)
        mEntryTextureCount = 128;

    for (u32 i = 0; i < 128; i++) {
        DebugTexture* texture = mEntryTextureCount > i ? &mEntryTextures[i] : mEntryTextures;
        // DebugTexture embeds its intrusive list node right after the vtable, matching the layout
        // of sead::TListNode<DebugTexture*>, so it can be handed to the list directly.
        mFreeTextures.pushBack(static_cast<sead::TListNode<DebugTexture*>*>(&texture->mListNode));
    }
}

void DebugTextureDrawer::draw(agl::DrawContext*, const sead::LogicalFrameBuffer&,
                              const sead::Viewport&) const {
    if (mDrawEnabled)
        PrimitiveTexture::instance()->entryDebugPage();
}

void DebugTextureDrawer::clearEntryTextures() {}

}  // namespace agl::utl
