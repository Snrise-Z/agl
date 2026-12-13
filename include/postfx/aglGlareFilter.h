#pragma once

#include "utility/aglParameter.h"

namespace agl::pfx {

class GlareFilterParameter {
public:
    GlareFilterParameter();
    virtual ~GlareFilterParameter();

    void initialize(utl::IParameterObj* param_obj, sead::Heap* heap);

private:
    utl::Parameter<s32> mGlareType;                  // 0x08
    utl::Parameter<bool> mIsReduceSeedRender;        // 0x28
    utl::Parameter<bool> mIsReduceMergeBuf;          // 0x48
    utl::Parameter<bool> mIsDepth16;                 // 0x68
    utl::Parameter<s32> mSeedIdx;                    // 0x88
    utl::Parameter<s32> mMergeIdx;                   // 0xa8
    utl::Parameter<bool> mIsEnableLag;               // 0xc8
    utl::Parameter<f32> mLagDamp;                    // 0xe8
    utl::Parameter<sead::Color4f> mLagColor;         // 0x108
    utl::Parameter<s32> mAnamorphicSpikeIdx;         // 0x130
    utl::Parameter<sead::Color4f> mAnamorphicColor;  // 0x150
};

static_assert(sizeof(GlareFilterParameter) == 0x178);

}  // namespace agl::pfx
