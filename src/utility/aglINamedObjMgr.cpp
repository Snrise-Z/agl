#include "utility/aglINamedObjMgr.h"

#include <gsys/gsysINamedObj.h>
#include "detail/aglRootNode.h"

namespace agl::utl {

void INamedObjMgr::Group::reset(const sead::SafeString& name) {
    mName.copy(name);

    if (name == INamedObj::getDefaultGroupName())
        detail::RootNode::setNodeMeta(this, "Icon=FOLDER_RED");
    else
        detail::RootNode::setNodeMeta(this, "Icon=FOLDER_GREEN");
}

}  // namespace agl::utl
