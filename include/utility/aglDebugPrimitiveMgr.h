#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>

namespace sead {
class Heap;
}

namespace agl::utl {

class DebugPrimitiveMgr : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(DebugPrimitiveMgr)

public:
    DebugPrimitiveMgr() {}
    virtual ~DebugPrimitiveMgr();
};

}  // namespace agl::utl
