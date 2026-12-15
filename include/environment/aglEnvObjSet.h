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

    const sead::SafeString& getName() const { return mName.ref(); }

    agl::utl::Parameter<sead::FixedSafeString<32>> mName;  // 0x90

private:
    u8 _e0[0x90];  // 0xe0
};

}  // namespace agl::env
