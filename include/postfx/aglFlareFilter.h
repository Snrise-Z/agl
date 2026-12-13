#pragma once

#include <container/seadBuffer.h>

#include "utility/aglParameter.h"

namespace agl::pfx {

class FlareFilterParameter {
public:
    FlareFilterParameter();
    virtual ~FlareFilterParameter();

    void initialize(utl::IParameterObj* param_obj, sead::Heap* heap);

private:
    utl::Parameter<sead::Color4f> mColor;                     // 0x08
    utl::Parameter<bool> mBlurAfterFlare;                     // 0x30
    utl::Parameter<bool> mIsEnableThreshold;                  // 0x50
    utl::Parameter<f32> mThreshold;                           // 0x70
    utl::Parameter<s32> mGhostNum;                            // 0x90
    utl::Parameter<f32> mGhostDispersal;                      // 0xb0
    sead::Buffer<utl::Parameter<sead::Color4f>> mGhostColor;  // 0xd0
    utl::Parameter<bool> mIsEnableHalo;                       // 0xe0
    utl::Parameter<f32> mHaloWidth;                           // 0x100
    utl::Parameter<sead::Color4f> mHaloColor;                 // 0x120
    utl::Parameter<bool> mIsEnableChromaDistortion;           // 0x148
    utl::Parameter<sead::Vector3f> mChromaDistortion;         // 0x168
    utl::Parameter<f32> mChromaDistortionScale;               // 0x190
};

static_assert(sizeof(FlareFilterParameter) == 0x1b0);

}  // namespace agl::pfx
