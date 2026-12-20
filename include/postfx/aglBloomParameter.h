#pragma once

#include <container/seadSafeArray.h>

#include "utility/aglParameter.h"

namespace agl::pfx {

class BloomParameter {
public:
    class Gather {
    public:
        utl::Parameter<f32> mThreshhold;             // 0x00
        utl::Parameter<f32> mThresholdRange;         // 0x20
        utl::Parameter<f32> mIntensity;              // 0x40
        utl::Parameter<sead::Color4f> mFinalGather;  // 0x60
        utl::Parameter<f32> mExpand;                 // 0x88
    };

    class Depth {
    public:
        utl::Parameter<bool> mIsEnable;   // 0x00
        utl::Parameter<f32> mStart;       // 0x20
        utl::Parameter<f32> mEnd;         // 0x40
        utl::Parameter<f32> mValue;       // 0x60
        utl::Parameter<f32> mValueStart;  // 0x80
    };

    BloomParameter();

    void initialize(utl::IParameterObj* param_obj, sead::Heap* heap);

    /// Whether the depth entry at the given index is enabled.
    bool isDepthEnabled(s32 index) const { return mDepth[index].mIsEnable.ref(); }

private:
    Gather mGather[2];                                 // 0x000
    sead::UnsafeArray<Depth, 3> mDepth;                // 0x150
    utl::Parameter<sead::Color4f> mColor1;             // 0x330
    utl::Parameter<sead::Color4f> mColor2;             // 0x358
    utl::Parameter<sead::Color4f> mColor3;             // 0x380
    utl::Parameter<sead::Color4f> mColor4;             // 0x3a8
    utl::Parameter<s32> mEditType;                     // 0x3d0
    utl::Parameter<s32> mFinalBlend;                   // 0x3f0
    utl::Parameter<sead::Color4f> mThreshholdBalance;  // 0x410
    utl::Parameter<s32> mExType;                       // 0x438
    utl::Parameter<s32> mExIteration;                  // 0x458
    utl::Parameter<bool> mIsEnableDepthClamp;          // 0x478
    utl::Parameter<bool> mIsEnableLuminanceOffset;     // 0x498
    utl::Parameter<bool> mIsEnableClampedLuminance;    // 0x4b8
    utl::Parameter<f32> mLuminanceIntensity;           // 0x4d8
    utl::Parameter<f32> mAspect;                       // 0x4f8
    utl::Parameter<f32> mClampedLuminance;             // 0x518
    s32 mLuminanceType = 0;                            // 0x538
    u16 _53c = 0;                                      // 0x53c
    f32 mLuminanceWeights[3];                          // 0x540
};

static_assert(sizeof(BloomParameter) == 0x550);

}  // namespace agl::pfx
