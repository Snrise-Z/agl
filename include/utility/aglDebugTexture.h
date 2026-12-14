#pragma once

#include <basis/seadTypes.h>
#include <container/seadListImpl.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Utils/Types.h"

namespace agl {
class TextureData;
}

namespace sead {
class ListImpl;
}

namespace agl::utl {

class DebugTextureDrawer;

class DebugTexture {
public:
    DebugTexture();
    virtual ~DebugTexture();

private:
    friend class DebugTextureDrawer;

    sead::ListNode mListNode;         // 0x08
    DebugTexture* mSelf;              // 0x18
    sead::ListImpl* mOwnerList;       // 0x20
    sead::FixedSafeString<32> mName;  // 0x28
    agl::TextureData* mTextureData;   // 0x60
    u16 _68;                          // 0x68
    u32 _6c;                          // 0x6c
    void* _70;                        // 0x70
    u8 _78;                           // 0x78
    bool mIsAllocated;                // 0x79
};

KSYS_CHECK_SIZE_NX150(DebugTexture, 0x80);

}  // namespace agl::utl
