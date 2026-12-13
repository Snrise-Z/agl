#pragma once

#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "environment/aglEnvObjBuffer.h"
#include "utility/aglINamedObjIndexCallback.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterList.h"

namespace agl::env {

// TODO: this class has not been decompiled yet.
class EnvObjSet : public EnvObjBuffer,
                  public agl::utl::INamedObjIndexCallback,
                  public agl::utl::IParameterList,
                  public sead::hostio::Node {
public:
    ~EnvObjSet();

    const sead::SafeString& getName() const { return mName.ref(); }

private:
    agl::utl::Parameter<sead::FixedSafeString<32>> mName;  // 0x90
    u8 _e0[0x90];                                          // 0xe0
};

}  // namespace agl::env
