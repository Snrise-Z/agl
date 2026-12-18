#include "utility/aglINamedObjMgr.h"

#include <gsys/gsysINamedObj.h>
#include "detail/aglRootNode.h"
#include "utility/aglINamedObjIndex.h"

namespace agl::utl {

namespace {

// Offset of the node the index is linked into INamedObjMgr::mIndexList with.
constexpr s32 cIndexListNodeOffset = 0x58;

}  // namespace

INamedObjMgr::INamedObjMgr() {
    mIndexList.initOffset(cIndexListNodeOffset);
}

void INamedObjMgr::initialize(u32 max_named_obj_num, u32 max_group_num, sead::Heap* heap) {
    mNamedObjs.allocBuffer(max_named_obj_num, heap, 8);
    mGroups.tryAllocBuffer(max_group_num, heap, 8);
    mGroupPtrs.allocBuffer(max_group_num, heap, 8);

    s32 i = 0;
    for (Group& group : mGroups) {
        group.mPath.copy("", 0);
        group.mpMgr = this;
        group.mIndex = i++;
    }
}

void INamedObjMgr::pushBackNamedObj(INamedObj* obj) {
    mNamedObjs.pushBack(obj);
}

void INamedObjMgr::updateList() {
    if ((mFlags & cFlagNeedsUpdate) == 0)
        return;

    constructList();

    for (INamedObjIndex& index : mIndexList)
        index.syncNameToIndex();

    mFlags &= ~cFlagNeedsUpdate;
}

s32 INamedObjMgr::getNamedObjNum(s32 group_index) const {
    return mNamedObjs.size();
}

const sead::SafeString& INamedObjMgr::getSaveFilePath() const {
    return sead::SafeString::cEmptyString;
}

void INamedObjMgr::listenPropertyEventFromGroup(GroupEventType event_type, Group* group) {}

void INamedObjMgr::Group::reset(const sead::SafeString& name) {
    mName.copy(name);

    if (name == INamedObj::getDefaultGroupName())
        detail::RootNode::setNodeMeta(this, "Icon=FOLDER_RED");
    else
        detail::RootNode::setNodeMeta(this, "Icon=FOLDER_GREEN");
}

}  // namespace agl::utl

namespace sead {
template bool Buffer<agl::utl::INamedObjMgr::Group>::tryAllocBuffer(s32, Heap*, s32);
}
