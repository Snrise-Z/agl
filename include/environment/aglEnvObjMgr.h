#pragma once

#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include <thread/seadCriticalSection.h>
#include "environment/aglEnvObjBuffer.h"
#include "utility/aglINamedObjMgr.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterList.h"

namespace sead {
class Heap;
}  // namespace sead

namespace agl::env {

class EnvObj;

// Owns the environment objects of a scene and exposes them to the game through the named object
// and parameter IO interfaces. The objects are grouped by their registered type; each type is
// represented by one TypeList that the type's objects are registered with.
class EnvObjMgr : public EnvObjBuffer,
                  public agl::utl::INamedObjMgr,
                  public agl::utl::IParameterIO {
public:
    class InitArg : public EnvObjBuffer::AllocateArg {
    public:
        InitArg();

    private:
        u32 _20c = 0x100;

    public:
        /// The number of views the environment objects are updated for.
        u32 mNumViews = 1;  // 0x210
    };

    // Parameter list of one environment object type. It is a child of the manager's parameter IO
    // and the parent of every object of that type, which is what its XML is written to.
    class TypeList : public agl::utl::IParameterList, public sead::hostio::Node {
    public:
        TypeList() = default;

    private:
        friend class EnvObjMgr;

        s32 mType;         // 0x50
        EnvObjMgr* mpMgr;  // 0x58
    };

    EnvObjMgr();
    ~EnvObjMgr() override;

    void initialize(const InitArg& arg, sead::Heap* heap);
    void clear(int type);

    // Marks the list of enabled objects as needing a rebuild, which update() performs.
    void markActiveListDirty() { mActiveListDirty |= 1; }

    bool save(const sead::SafeString& path, u32 buffer_size) const override;
    void applyResParameterArchive(agl::utl::ResParameterArchive arc) override;

    const sead::SafeString& getSaveFilePath() const override;
    s32 getNamedObjNum(s32 group_index) const override;
    void listenPropertyEventFromGroup(GroupEventType event_type, Group* group) override;

private:
    bool saveParamsToXml(const sead::SafeString& path, u32 flags, s32 group_index) const;
    void applyResource_(agl::utl::ResParameterArchive arc_a, agl::utl::ResParameterArchive arc_b,
                        f32 t, s32 group_index);

    u32 mActiveListDirty;  // 0x260, bit 0: the list of enabled objects must be rebuilt
    u8 _268[0x28];         // 0x268
    sead::CriticalSection mCriticalSection;  // 0x290
    u8 _2d0[0x198];                          // 0x2d0
    sead::Buffer<TypeList> mTypeLists;       // 0x468
    u8 _478[0x18];                           // 0x478
};
KSYS_CHECK_SIZE_NX150(EnvObjMgr, 0x490);

static_assert(offsetof(EnvObjMgr::InitArg, mNumViews) == 0x210,
              "EnvObjMgr::InitArg::mNumViews offset mismatch");

}  // namespace agl::env
