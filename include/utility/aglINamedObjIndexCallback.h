#pragma once

namespace agl::utl {

class INamedObjIndex;

// TODO: this class has not been decompiled yet. It is one of the base classes of
// agl::env::EnvObjSet.
class INamedObjIndexCallback {
public:
    virtual void callbackSyncNameToIndex(INamedObjIndex* obj);
    virtual void callbackSyncIndexToName(INamedObjIndex* obj);
};

}  // namespace agl::utl
