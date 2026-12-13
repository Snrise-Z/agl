#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include "driver/aglGraphicsDriverMgr.h"

namespace agl::driver {

class NVNMgr : public GraphicsDriverMgr {
public:
    NVNMgr();
    ~NVNMgr() override;

    static NVNMgr* createInstance(sead::Heap* heap);
    static NVNMgr* instance() { return static_cast<NVNMgr*>(GraphicsDriverMgr::sInstance); }

    void initialize(sead::Heap* heap, sead::Heap* debug_heap);
};

// TODO: need sead::Graphics reversing...
// static_assert(sizeof(NVNMgr) == 0x548);

}  // namespace agl::driver
