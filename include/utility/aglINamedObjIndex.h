#pragma once

#include <prim/seadSafeString.h>
#include "utility/aglParameter.h"

namespace agl::utl {

class INamedObjMgr;

// Base class of the objects that refer to a named object by name and index (agl::env::EnvObj::Index
// and agl::env::EnvObjSet::Ref). The name is a parameter, and the index of the object with that
// name is looked up through the named object manager the index is bound to.
class INamedObjIndex : public Parameter<sead::FixedSafeString<32>> {
public:
    INamedObjIndex();
    INamedObjIndex(const sead::FixedSafeString<32>& name, const sead::SafeString& label,
                   const sead::SafeString& meta, IParameterObj* param_obj);
    ~INamedObjIndex() override;

    void bind(INamedObjMgr* mgr);
    void syncNameToIndex();

    virtual const sead::SafeString& getNamedObjName(s32 obj_index) const = 0;
    virtual s32 getNamedObjNum() const = 0;

protected:
    u8 _50[0x20];         // 0x50
    INamedObjMgr* mpMgr;  // 0x70
};

}  // namespace agl::utl
