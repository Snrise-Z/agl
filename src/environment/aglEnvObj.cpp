#include "environment/aglEnvObj.h"
#include "environment/aglEnvObjMgr.h"
#include "utility/aglINamedObjMgr.h"

namespace agl::env {

void EnvObj::setEnable(bool enable) {
    // The parameter stores the flag as a byte; read it raw so the change test matches the
    // original's byte comparison.
    const u8 enabled = *static_cast<u8*>(mEnable.ptr());
    if ((enabled != 0) != enable) {
        mEnable.ref() = enable;
        mpMgr->markActiveListDirty();
    }
}

EnvObj::Index::~Index() {
#ifdef MATCHING_HACK_NX_CLANG
    // Keeps the destructor from being folded into the base destructor, which would drop the store
    // of this class's vtable pointer.
    asm("");
#endif
}

const sead::SafeString& EnvObj::Index::getNamedObjName(s32 obj_index) const {
    return mpMgr->getNamedObjName(obj_index, mGroupIndex);
}

s32 EnvObj::Index::getNamedObjNum() const {
    return mpMgr->getNamedObjNum(mGroupIndex);
}

}  // namespace agl::env
