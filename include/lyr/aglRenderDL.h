#pragma once

#include <nn/os/os_TickTypes.h>
#include <basis/seadTypes.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglDisplayList.h"

namespace agl::lyr {

class Layer;

/// A compiled display list for a single layer job.
class RenderDL : public DisplayList {
public:
    RenderDL();
    virtual ~RenderDL();

    void copyToRenderDL(RenderDL* other) const;
    static s32 compare(const RenderDL* a, const RenderDL* b);

private:
    friend class RenderDisplay;

    s32 mSortKey;             // 0x260
    const Layer* mLayer;      // 0x268
    nn::os::Tick mBeginTime;  // 0x270
    nn::os::Tick mEndTime;    // 0x278
    u8 mFlag;                 // 0x280
};
KSYS_CHECK_SIZE_NX150(RenderDL, 0x288);

}  // namespace agl::lyr
