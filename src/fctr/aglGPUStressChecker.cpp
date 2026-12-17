#include "fctr/aglGPUStressChecker.h"

#include <basis/seadNew.h>
#include <heap/seadHeap.h>
#include "perf/aglGPUTimeStamp.h"
#include "perf/aglGPUTimeStampArray.h"

namespace agl::fctr {

SEAD_SINGLETON_DISPOSER_IMPL(GPUStressChecker)

void GPUStressChecker::initialize(sead::Heap* heap) {
    mFlags = 1;

    for (s32 i = 0; i < 3; i++) {
        perf::GPUTimeStampArray* time_stamp_array = new (heap, 8) perf::GPUTimeStampArray();
        time_stamp_array->mReportedMask = 0;
        mTimeStampArrays[i] = time_stamp_array;
        time_stamp_array->allocBuffer(1, heap);
        time_stamp_array->mReportedMask = 0;
    }

    for (s32 i = 0; i < 2; i++) {
        View& view = mViews[i];
        view.mFrameTime = 0.0f;
        view.mValue = 0.0f;
        view.mHistory.tryAllocBuffer(20, heap);
        view.mHistory.clear();
    }
}

void GPUStressChecker::start(agl::DrawContext* draw_context) const {
    if ((mFlags & 1) == 0)
        return;

    perf::GPUTimeStampArray* time_stamp_array = mTimeStampArrays[1];
    time_stamp_array->mSlots[0].mTimeStamps->startTop(draw_context);
    time_stamp_array->mSlots[1].mTimeStamps->startBottom(draw_context);
    time_stamp_array->mReportedMask |= 1;
}

void GPUStressChecker::end(agl::DrawContext* draw_context) const {
    if ((mFlags & 1) == 0)
        return;

    perf::GPUTimeStampArray* time_stamp_array = mTimeStampArrays[1];
    time_stamp_array->mSlots[2].mTimeStamps->startBottom(draw_context);
    time_stamp_array->mReportedMask |= 2;
}

GPUStressChecker::~GPUStressChecker() {}

}  // namespace agl::fctr
