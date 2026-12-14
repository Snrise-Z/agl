#include "lyr/aglRenderDL.h"

#include "common/aglDisplayList.h"
#include "lyr/aglLayer.h"

namespace agl::lyr {

RenderDL::RenderDL()
    : mSortKey(0), mLayer(nullptr), mBeginTime(nn::os::GetSystemTick()),
      mEndTime(nn::os::GetSystemTick()), mFlag(0) {}

RenderDL::~RenderDL() {}

void RenderDL::copyToRenderDL(RenderDL* other) const {
    DisplayList::copyTo(other);
    other->mBeginTime = mBeginTime;
    other->mEndTime = mEndTime;
    other->mSortKey = mSortKey;
    other->mFlag = mFlag;
    other->mLayer = mLayer;
}

s32 RenderDL::compare(const RenderDL* a, const RenderDL* b) {
    return a->mSortKey - b->mSortKey;
}

}  // namespace agl::lyr
