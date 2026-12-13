#include "environment/aglEnvObj.h"
#include "environment/aglEnvObjMgr.h"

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

}  // namespace agl::env
