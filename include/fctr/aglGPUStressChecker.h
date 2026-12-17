#pragma once

#include <basis/seadTypes.h>
#include <container/seadRingBuffer.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace perf {
class GPUTimeStampArray;
}

namespace fctr {

/// Monitors the GPU frame time and provides the current measured stress values.
class GPUStressChecker : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(GPUStressChecker)

public:
    GPUStressChecker() = default;

    /// One sample of the moving averages kept for a view.
    struct Record {
        f32 mValue;        // 0x00
        f32 mAverage3;     // 0x04
        f32 mAverage5;     // 0x08
        f32 mDelta;        // 0x0c
        f32 mDelta2;       // 0x10
        f32 mStressValue;  // 0x14
    };
    static_assert(sizeof(Record) == 0x18);

    /// Per-view stress tracking data.
    struct View {
        f32 mFrameTime;                     // 0x00
        f32 mValue;                         // 0x04
        sead::RingBuffer<Record> mHistory;  // 0x08
    };
    static_assert(sizeof(View) == 0x20);

    void initialize(sead::Heap* heap);
    void calc();
    void start(agl::DrawContext* draw_context) const;
    void end(agl::DrawContext* draw_context) const;

    View mViews[2];  // 0x28

    // Bit 0: the checker has been initialized, bit 1: both GPU time stamps were reported.
    u32 mFlags = 0;                                // 0x68
    u32 mViewLimit = 1;                            // 0x6c
    s32 mCurrentView = 0;                          // 0x70
    perf::GPUTimeStampArray* mTimeStampArrays[3];  // 0x78

    // Reference values for the stress adjustment; not used by the decompiled methods yet.
    f32 mValueThreshold = 95.0f;  // 0x90
    f32 mHoldCount = 2.0f;        // 0x94
    f32 mUpRate = 0.03f;          // 0x98
    f32 mDownRate = 0.05f;        // 0x9c

private:
    virtual ~GPUStressChecker();
};
KSYS_CHECK_SIZE_NX150(GPUStressChecker, 0xa0);

}  // namespace fctr
}  // namespace agl
