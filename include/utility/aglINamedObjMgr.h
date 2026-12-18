#pragma once

#include <container/seadBuffer.h>
#include <container/seadOffsetList.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl::env {
class EnvObjMgr;
}

namespace agl::utl {

class INamedObj;
class INamedObjIndex;

// Manages the objects that can be looked up by name (e.g. agl::env::EnvObj). The objects are
// sorted by type and name, and each group of objects that shares the same group name is
// represented by one Group. A group can then be saved to or loaded from a parameter file.
class INamedObjMgr : public sead::hostio::Node {
public:
    class Group : public sead::hostio::Node {
    public:
        void reset(const sead::SafeString& name);
        virtual ~Group();

    private:
        friend class INamedObjMgr;
        friend class agl::env::EnvObjMgr;

        INamedObjMgr* mpMgr = nullptr;        // 0x08
        s32 mIndex;                           // 0x10
        sead::FixedSafeString<32> mName{""};  // 0x18
        sead::FixedSafeString<256> mPath;     // 0x50
    };

    // Actions the hostio interface sends when the user picks one of the commands of a group node.
    enum GroupEventType {
        cGroupEventType_Save = 0,        // save the group's parameters to the default file
        cGroupEventType_SaveToFile = 1,  // save the group's parameters to the loaded file
        cGroupEventType_Load = 2,        // load the group's parameters from the default file
        cGroupEventType_Clear = 3,       // clear the group's objects
    };

    INamedObjMgr();
    virtual ~INamedObjMgr();

    void initialize(u32 max_named_obj_num, u32 max_group_num, sead::Heap* heap);
    void pushBackNamedObj(INamedObj* obj);
    void updateList();
    void constructListByName(bool);
    void constructListByGroup(bool);

    virtual const sead::SafeString& getNamedObjName(s32 obj_index, s32 group_index) const;
    virtual s32 getNamedObjNum(s32 group_index) const;
    virtual void constructList();
    virtual const sead::SafeString& getSaveFilePath() const;
    virtual void listenPropertyEventFromGroup(GroupEventType event_type, Group* group);

protected:
    // Bit 0: the group and index lists must be constructed by updateList().
    static constexpr u16 cFlagNeedsUpdate = 1;

    sead::PtrArray<INamedObj> mNamedObjs;         // 0x08
    sead::Buffer<Group> mGroups;                  // 0x18
    sead::PtrArray<Group> mGroupPtrs;             // 0x28
    sead::OffsetList<INamedObjIndex> mIndexList;  // 0x38
    s32 mGroupIndex = -1;                         // 0x50
    u16 mFlags = cFlagNeedsUpdate;                // 0x54
};

KSYS_CHECK_SIZE_NX150(INamedObjMgr, 0x58);
KSYS_CHECK_SIZE_NX150(INamedObjMgr::Group, 0x168);

}  // namespace agl::utl
