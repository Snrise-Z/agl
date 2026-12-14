#include "utility/aglDynamicTextureAllocator.h"

#include "detail/aglRootNode.h"

namespace agl::utl {

// The constructor is defined here, next to the singleton entry points, so that createInstance can
// inline it the same way the original does.
DynamicTextureAllocator::DynamicTextureAllocator() {
    mFlags |= 0x200;
    detail::RootNode::setNodeMeta(this, "Icon=TEXTURE");
}

SEAD_SINGLETON_DISPOSER_IMPL(DynamicTextureAllocator)

}  // namespace agl::utl
