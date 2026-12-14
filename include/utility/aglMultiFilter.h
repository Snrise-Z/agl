#pragma once

#include <container/seadTList.h>
#include <hostio/seadHostIONode.h>
#include "utility/aglMultiFilterUnit.h"
#include "utility/aglParameterIO.h"

namespace agl::utl {

class MultiFilterUnit;

// Only the members required by MultiFilterUnit are modelled here so far; the rest of the
// class follows after mInactiveFilterList.
class MultiFilter : public sead::hostio::Node, public IParameterIO {
public:
    sead::TList<MultiFilterUnit*> mActiveFilterList;    // 0x1d8
    sead::TList<MultiFilterUnit*> mInactiveFilterList;  // 0x1f0
};

}  // namespace agl::utl
