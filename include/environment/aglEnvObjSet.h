#pragma once

#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Utils/Types.h"
#include "environment/aglEnvObjBuffer.h"
#include "utility/aglINamedObjIndexCallback.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterList.h"
#include "utility/aglParameterObj.h"

namespace agl::env {

class EnvObjMgr;

// TODO: this class has not been decompiled yet.
class EnvObjSet : public EnvObjBuffer,
                  public agl::utl::INamedObjIndexCallback,
                  public agl::utl::IParameterList,
                  public sead::hostio::Node {
public:
    /// A reference to an environment object of the set: the index of the object inside the set and
    /// the name of the object, which is synchronised with the index.
    class Ref : public agl::utl::IParameterObj, public EnvObj::Index {
    public:
        ~Ref() override;

        /// The type name of the referenced environment object.
        agl::utl::Parameter<sead::FixedSafeString<32>> mType;  // 0xb0

    protected:
        bool isApply_(agl::utl::ResParameterObj res) const override;
    };
    KSYS_CHECK_SIZE_NX150(Ref, 0x100);

    EnvObjSet();
    ~EnvObjSet();

    void allocBuffer(const AllocateArg& arg, sead::Heap* heap) override;
    void bind(EnvObjMgr* env_obj_mgr);

    /// Makes the first reference of the set that does not name an environment object refer to the
    /// given object, and returns whether such a reference was found.
    bool pushBack(EnvObj* obj);

    const sead::SafeString& getName() const { return mName.ref(); }

    agl::utl::Parameter<sead::FixedSafeString<32>> mName;  // 0x90
    /// The parameters that describe the set itself.
    agl::utl::ParameterList mEnvObjRefParamList;  // 0xe0
    u8 _128[8];                                   // 0x128
    /// The parameters of the set, one parameter object per set.
    agl::utl::ParameterObj mSetting;  // 0x130
    /// The references to the environment objects of the set.
    sead::Buffer<Ref> mRefs;  // 0x160
};
KSYS_CHECK_SIZE_NX150(EnvObjSet, 0x170);

}  // namespace agl::env
