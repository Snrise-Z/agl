#pragma once

#include <prim/seadSafeString.h>

namespace sead::hostio {
class Node;
}

namespace agl::detail {

// TODO: this class has not been decompiled yet.
class RootNode {
public:
    static void setNodeMeta(sead::hostio::Node* node, const sead::SafeString& meta);
};

}  // namespace agl::detail
