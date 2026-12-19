#pragma once

#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "environment/aglEnvObjBuffer.h"
#include "utility/aglINamedObjIndexCallback.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterList.h"

namespace agl::env {

class EnvObjMgr;

// TODO: this class has not been decompiled yet.
class EnvObjSet : public EnvObjBuffer,
                  public agl::utl::INamedObjIndexCallback,
                  public agl::utl::IParameterList,
                  public sead::hostio::Node {
public:
    EnvObjSet();
    ~EnvObjSet();

    void bind(EnvObjMgr* env_obj_mgr);

    /// Makes the first reference of the set that does not name an environment object refer to the
    /// given object, and returns whether such a reference was found.
    bool pushBack(EnvObj* obj);

    const sead::SafeString& getName() const { return mName.ref(); }

    agl::utl::Parameter<sead::FixedSafeString<32>> mName;  // 0x90

private:
    u8 _e0[0x90];  // 0xe0
};

}  // namespace agl::env
