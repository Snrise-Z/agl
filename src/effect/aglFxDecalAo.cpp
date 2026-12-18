#include "effect/aglFxDecalAo.h"

#include "detail/aglRootNode.h"

namespace agl::fx {

DecalAo::DecalAo() {
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mIsEnableColorR = false;
    mIsEnableColorG = false;
    mIsEnableColorB = false;
    mIsEnableColorA = true;
}

DecalAo::~DecalAo() {}

}  // namespace agl::fx
