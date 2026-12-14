#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include <prim/seadTypedBitFlag.h>

namespace agl {

class DisplayList;

// A lightweight handle that allows a recorded DisplayList to be called from another command buffer.
class ExecuteDisplayList {
public:
private:
    friend class DisplayList;

    enum class Flag : u8 {
        isValid = 1 << 0,     // the handle holds a command handle that can be called
        isRecorded = 1 << 1,  // the handle was copied from a finised display list
    };

    sead::TypedBitFlag<Flag, u8> mFlag;  // 0x0
    NVNcommandHandle mCommandHandle;     // 0x8
};

}  // namespace agl
