#include "detail/aglRootNode.h"

#include "detail/aglPrivateResource.h"

namespace agl::detail {

RootNode::RootNode() : mName(sead::SafeString::cEmptyString) {}

RootNode::~RootNode() {}

SEAD_SINGLETON_DISPOSER_IMPL(RootNode)

void RootNode::initialize(sead::Heap* heap, const sead::SafeString& name) {
    if (name == sead::SafeString::cEmptyString) {
        mName.copy(sead::SafeString::cEmptyString);
    } else {
        mName.copy(",");
        mName.append(name);
    }

    setNodeMeta(this, "Icon = DRAW, Order = -1");
}

void RootNode::setNodeMeta(sead::hostio::Node* node, const sead::SafeString& meta) {
    if (sInstance == nullptr || PrivateResource::instance()->getDebugHeap() == nullptr)
        return;

    sead::FormatFixedSafeString<1024> str("%s%s", meta.cstr(), sInstance->mName.cstr());
#ifdef SEAD_DEBUG
    node->setNodeMeta(str);
#endif
}

}  // namespace agl::detail
