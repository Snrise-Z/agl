#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "common/aglTextureDataSerializer.h"

namespace agl::utl {

// TODO
class ScreenShotMgr : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(ScreenShotMgr)
    ScreenShotMgr();
    virtual ~ScreenShotMgr();

public:
    void reserveCaptureWithDebugHeap(bool unk, agl::TextureDataSerializerTGA::TGAFormat format,
                                     const sead::SafeString&, bool unk2);

private:
    u8 _28[0x778 - 0x28];  // 0x28, data members not decompiled yet
};

}  // namespace agl::utl
