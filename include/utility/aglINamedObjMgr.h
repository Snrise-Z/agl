#pragma once

#include <container/seadBuffer.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>

namespace sead {
class Heap;
}

namespace agl::utl {

class INamedObj;

// TODO: only the members needed by INamedObjMgr::Group have been decompiled so far.
class INamedObjMgr : public sead::hostio::Node {
public:
    class Group : public sead::hostio::Node {
    public:
        void reset(const sead::SafeString& name);
        virtual ~Group();

    private:
        friend class INamedObjMgr;

        INamedObjMgr* mpMgr;              // 0x08
        s32 mIndex;                       // 0x10
        sead::FixedSafeString<32> mName;  // 0x18
        u8 _50[0x118];                    // 0x50
    };

    INamedObjMgr();
    virtual ~INamedObjMgr();

    void initialize(u32 max_named_obj_num, u32 max_group_num, sead::Heap* heap);
    void pushBackNamedObj(INamedObj* obj);
    void updateList();
    void constructList();
    void constructListByName(bool);
    void constructListByGroup(bool);

    virtual const sead::SafeString& getNamedObjName(s32 obj_index, s32 group_index) const;
    virtual s32 getNamedObjNum(s32 group_index) const;

    const sead::SafeString& getSaveFilePath() const;

private:
    sead::PtrArrayImpl mNamedObjs;  // 0x08
    sead::Buffer<Group> mGroups;    // 0x18
    u8 _28[0x88 - 0x28];            // 0x28
};

static_assert(sizeof(INamedObjMgr::Group) == 0x168);

}  // namespace agl::utl
