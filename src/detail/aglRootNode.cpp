#include "detail/aglRootNode.h"

namespace agl::detail {

RootNode::RootNode() : mName(sead::SafeString::cEmptyString) {}

SEAD_SINGLETON_DISPOSER_IMPL(RootNode)

}  // namespace agl::detail
