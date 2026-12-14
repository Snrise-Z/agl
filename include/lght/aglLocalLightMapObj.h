#pragma once

#include <basis/seadTypes.h>
#include "KingSystem/Utils/Types.h"

namespace agl::lght {

/// A local light map object. Only the create argument is modelled so far.
class LocalLightMapObj {
public:
    class CreateArg {
    public:
        CreateArg();
        virtual ~CreateArg();

        u32 mLightMapSize;  // 0x08
        u8 mMipLevelNum;    // 0x0c
    };
    KSYS_CHECK_SIZE_NX150(CreateArg, 0x10);
};

}  // namespace agl::lght
