#pragma once

#include <heap/seadDisposer.h>
#include <prim/seadSafeString.h>

namespace sead {
class Heap;
}

namespace sead::hostio {
class Node;
}

namespace agl::detail {

// TODO: this class has not been decompiled yet.
class RootNode {
    SEAD_SINGLETON_DISPOSER(RootNode)

public:
    RootNode();
    virtual ~RootNode();

    void initialize(sead::Heap* heap, const sead::SafeString& name);

    static void setNodeMeta(sead::hostio::Node* node, const sead::SafeString& meta);
};

}  // namespace agl::detail
