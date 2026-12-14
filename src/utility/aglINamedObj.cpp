#include <gsys/gsysINamedObj.h>

namespace agl::utl {

INamedObj::INamedObj() {}

INamedObj::~INamedObj() {}

const sead::SafeString& INamedObj::getObjName() const {
    return sead::SafeString::cEmptyString;
}

const sead::SafeString& INamedObj::getGroupName() const {
    return sead::SafeString::cEmptyString;
}

s32 INamedObj::getObjType() const {
    return 0;
}

bool INamedObj::isHostIOEnabled() const {
    return true;
}

const sead::SafeString& INamedObj::getDefaultGroupName() {
    static sead::SafeString sDefaultGroupName("default");
    return sDefaultGroupName;
}

}  // namespace agl::utl
