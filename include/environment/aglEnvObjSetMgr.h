#pragma once

#include <detail/aglRootNode.h>
#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "environment/aglEnvObjBuffer.h"
#include "environment/aglEnvObjMgr.h"
#include "environment/aglEnvObjSet.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterList.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl::env {

class EnvObjSetMgr : public agl::utl::IParameterIO, public sead::hostio::Node {
public:
    class InitArg {
    public:
        InitArg();
        virtual ~InitArg() = default;

    private:
        friend class EnvObjSetMgr;

        u32 mEnvObjSetMax = 0x100;
        u32 mTemplateMax = 0x40;
    };

    class Template : public agl::utl::IParameterList, public sead::hostio::Node {
    public:
        Template() { detail::RootNode::setNodeMeta(this, "Icon=FOLDER_GREEN"); }

        ~Template();

        void initialize(const sead::SafeString& name, const EnvObjBuffer::AllocateArg& arg, int num,
                        EnvObjMgr* env_obj_mgr, sead::Heap* heap);

        /// The number of environment object sets the template holds.
        s32 getSetNum() const { return mSets.size(); }
        /// The environment object set at the given index.
        EnvObjSet& getSet(s32 index) { return mSets[index]; }
        const EnvObjSet& getSet(s32 index) const { return mSets[index]; }

    private:
        friend class EnvObjSetMgr;

        agl::utl::ParameterObj mConfig;                        // 0x50
        agl::utl::Parameter<sead::FixedSafeString<32>> mType;  // 0x80
        EnvObjBuffer::AllocateArg mAllocateArg;                // 0xd0
        sead::Buffer<EnvObjSet> mSets;                         // 0x2e0
    };

    KSYS_CHECK_SIZE_NX150(Template, 0x2f0);

    EnvObjSetMgr();
    ~EnvObjSetMgr() override;

    void initialize(const InitArg& arg, EnvObjMgr* env_obj_mgr, sead::Heap* heap);
    s32 createTemplate(const sead::SafeString& name, const EnvObjBuffer::AllocateArg& arg, int num,
                       sead::Heap* heap);
    EnvObjSet* searchEnvObjSet(const sead::SafeString& name);
    const EnvObjSet* searchEnvObjSet(const sead::SafeString& name) const;
    s32 searchEnvObjSetIndex(const EnvObjSet* set) const;

    /// The number of environment object sets the manager holds.
    s32 getEnvObjSetNum() const { return mEnvObjSets.size(); }
    /// The environment object set at the given index.
    EnvObjSet* getEnvObjSet(s32 index) { return mEnvObjSets[index]; }
    const EnvObjSet* getEnvObjSet(s32 index) const { return mEnvObjSets[index]; }
    /// The environment object sets the manager holds, in template order.
    const sead::PtrArray<EnvObjSet>& getEnvObjSets() const { return mEnvObjSets; }

    /// The number of templates the manager created.
    s32 getTemplateCount() const { return mTemplateCount; }
    /// The template at the given index.
    Template* getTemplate(s32 index) { return &mTemplates[index]; }
    const Template* getTemplate(s32 index) const { return &mTemplates[index]; }

private:
    EnvObjMgr* mpEnvObjMgr;
    sead::Buffer<Template> mTemplates;  // 0x1e0

public:
    /// The environment object sets the manager created from its templates.
    sead::PtrArray<EnvObjSet> mEnvObjSets;  // 0x1f0

private:
    s32 mTemplateCount = 0;  // 0x200
};
KSYS_CHECK_SIZE_NX150(EnvObjSetMgr, 0x208);

static_assert(offsetof(EnvObjSetMgr, mEnvObjSets) == 0x1f0,
              "EnvObjSetMgr::mEnvObjSets offset mismatch");

}  // namespace agl::env
