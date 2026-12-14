#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include <thread/seadCriticalSection.h>

namespace sead {
class Heap;
}

namespace agl::detail {

// TODO: only the constructor and singleton disposer are decompiled.
class RootNode : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(RootNode)

public:
    RootNode();
    virtual ~RootNode();

    void initialize(sead::Heap* heap, const sead::SafeString& name);

    static void setNodeMeta(sead::hostio::Node* node, const sead::SafeString& meta);

private:
    sead::FixedSafeString<256> mName;        // 0x28
    sead::CriticalSection mCriticalSection;  // 0x140
};
static_assert(sizeof(RootNode) == 0x180);

}  // namespace agl::detail
