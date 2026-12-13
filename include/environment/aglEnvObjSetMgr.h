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

        ~Template() {
            if (mSets.size() > 0)
                mSets.freeBuffer();
        }

        void initialize(const sead::SafeString& name, const EnvObjBuffer::AllocateArg& arg, int num,
                        EnvObjMgr* env_obj_mgr, sead::Heap* heap);

    private:
        friend class EnvObjSetMgr;

        agl::utl::ParameterObj mConfig;                        // 0x50
        agl::utl::Parameter<sead::FixedSafeString<32>> mType;  // 0x80
        EnvObjBuffer::AllocateArg mAllocateArg;                // 0xd0
        sead::Buffer<EnvObjSet> mSets;                         // 0x2e0
    };

    EnvObjSetMgr();
    ~EnvObjSetMgr() override;

    void initialize(const InitArg& arg, EnvObjMgr* env_obj_mgr, sead::Heap* heap);
    s32 createTemplate(const sead::SafeString& name, const EnvObjBuffer::AllocateArg& arg, int num,
                       sead::Heap* heap);
    EnvObjSet* searchEnvObjSet(const sead::SafeString& name);
    const EnvObjSet* searchEnvObjSet(const sead::SafeString& name) const;
    s32 searchEnvObjSetIndex(const EnvObjSet* set) const;

private:
    EnvObjMgr* mpEnvObjMgr;
    sead::Buffer<Template> mTemplates;      // 0x1e0
    sead::PtrArray<EnvObjSet> mEnvObjSets;  // 0x1f0
    s32 mTemplateCount = 0;                 // 0x200
};

}  // namespace agl::env
