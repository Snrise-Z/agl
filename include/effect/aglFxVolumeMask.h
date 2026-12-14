#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>

#include "KingSystem/Utils/Types.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl::fx {

/// The volume mask post effect.
class VolumeMask {
public:
    class InitializeArg;

    /// One layer of the volume mask. The layer contains the parameters that describe its shape,
    /// blending and debug rendering.
    class UnitParameter : public utl::ParameterObj {
    public:
        UnitParameter();

        /* 0x30 */ utl::Parameter<bool> mIsEnable;
        /* 0x50 */ utl::Parameter<bool> mIsUseShadowMap;
        /* 0x70 */ utl::Parameter<s32> mType;
        /* 0x90 */ utl::Parameter<s32> mShapeType;
        /* 0xb0 */ utl::Parameter<f32> mRange;
        /* 0xd0 */ utl::Parameter<f32> mDensity;
        /* 0xf0 */ utl::Parameter<f32> mIntensity;
        /* 0x110 */ utl::Parameter<s32> mBlurType;
        /* 0x130 */ utl::Parameter<f32> mBlurScale;
        /* 0x150 */ utl::Parameter<f32> mRayScale;
        /* 0x170 */ utl::Parameter<s32> mDebugType;
        /* 0x190 */ utl::Parameter<sead::Color4f> mColor;
    };
    KSYS_CHECK_SIZE_NX150(UnitParameter, 0x1b8);

    VolumeMask();
    virtual ~VolumeMask();

    void initialize(const InitializeArg& arg, sead::Heap* heap);
    void reflectCommonConfig();
    void reflectUnitConfig(u32 unit);
    void postRead_();
};

}  // namespace agl::fx
