#include "environment/aglEnvObjSetMgr.h"

#include <detail/aglRootNode.h>
#include <heap/seadHeap.h>
#include <prim/seadSafeString.h>

namespace agl::env {

EnvObjSetMgr::InitArg::InitArg() {}

EnvObjSetMgr::EnvObjSetMgr() : agl::utl::IParameterIO("aglenvset", 2) {
    detail::RootNode::setNodeMeta(this, "Icon=FOLDER_ORENGE");
}

EnvObjSetMgr::~EnvObjSetMgr() {
    mTemplates.freeBuffer();
    mEnvObjSets.freeBuffer();
}

void EnvObjSetMgr::initialize(const InitArg& arg, EnvObjMgr* env_obj_mgr, sead::Heap* heap) {
    mpEnvObjMgr = env_obj_mgr;
    mTemplates.tryAllocBuffer(arg.mTemplateMax, heap, 8);
    mEnvObjSets.allocBuffer(arg.mEnvObjSetMax, heap, 8);
}

s32 EnvObjSetMgr::createTemplate(const sead::SafeString& name, const EnvObjBuffer::AllocateArg& arg,
                                 int num, sead::Heap* heap) {
    s32 index = mTemplateCount++;
    mTemplates[index].initialize(name, arg, num, mpEnvObjMgr, heap);
    addList(&mTemplates[index], sead::FormatFixedSafeString<1024>("%d", index));

    for (s32 i = 0; i < num; i++) {
        mEnvObjSets.pushBack(&mTemplates[index].mSets[i]);
    }
    return index;
}

EnvObjSetMgr::Template::~Template() {
    if (mSets.size() > 0)
        mSets.freeBuffer();
}

// NON_MATCHING: only register allocation and the null guard clang emits for the
// derived-to-base pointer adjustment differ; the logic is identical.
void EnvObjSetMgr::Template::initialize(const sead::SafeString& name,
                                        const EnvObjBuffer::AllocateArg& arg, int num,
                                        EnvObjMgr* env_obj_mgr, sead::Heap* heap) {
    mAllocateArg = arg;
    mType.initializeParameter(name, "type", "タイプ", nullptr);
    addObj(&mConfig, "config");

    mSets.tryAllocBuffer(num, heap, 8);
    EnvObjSet* sets = mSets.getBufferPtr();
    for (s32 i = 0; i < mSets.size(); i++) {
        EnvObjSet& set = sets[i];
        set.allocBuffer(arg, heap);
        set.mName.ref().copy(sead::FormatFixedSafeString<1024>("%s%d", name.cstr(), i));
        set.bind(env_obj_mgr);
        addList(&set, sead::FormatFixedSafeString<1024>("%d", i));
    }
}

EnvObjSet* EnvObjSetMgr::searchEnvObjSet(const sead::SafeString& name) {
    EnvObjSet** end = mEnvObjSets.dataEnd();
    for (EnvObjSet** it = mEnvObjSets.dataBegin(); it != end; ++it) {
        if ((*it)->getName() == name)
            return *it;
    }
    return nullptr;
}

const EnvObjSet* EnvObjSetMgr::searchEnvObjSet(const sead::SafeString& name) const {
    EnvObjSet** end = mEnvObjSets.dataEnd();
    for (EnvObjSet** it = mEnvObjSets.dataBegin(); it != end; ++it) {
        if ((*it)->getName() == name)
            return *it;
    }
    return nullptr;
}

s32 EnvObjSetMgr::searchEnvObjSetIndex(const EnvObjSet* set) const {
    EnvObjSet** it = mEnvObjSets.dataBegin();
    for (s32 i = 0; it != mEnvObjSets.dataEnd(); ++it, ++i) {
        if (*it == set)
            return i;
    }
    return -1;
}

}  // namespace agl::env
