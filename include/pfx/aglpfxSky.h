#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class ShaderProgram;
class ShaderProgramArchive;

namespace utl {
class DebugTexturePage;
}  // namespace utl

namespace pfx {

/// The sky: the lookup tables the atmosphere is precomputed into, the render targets of every
/// view and the parameters the sky is calculated with.
#pragma pack(push, 4)
class Sky : public utl::IParameterIO, public sead::hostio::Node {
public:
#pragma pack(pop)
    /// One view's worth of sky render targets.
    class Context {
    public:
        ~Context();

        /// The flags that select which parts of the view's sky are drawn.
        bool mEnable;            // 0x000
        bool mEnableScattering;  // 0x001
        bool mEnableEnvParam;    // 0x002
        bool mIsBelowHorizon;    // 0x003

        TextureSampler mTextureSampler0;        // 0x008
        TextureSampler mTextureSampler1;        // 0x178
        TextureSampler mTextureSampler2;        // 0x2e8
        TextureSampler* mCloudTextureSampler;   // 0x458
        f32 mCloudParam;                        // 0x460
        RenderBuffer mRenderBuffer;             // 0x468
        RenderTargetColor mRenderTargetColor0;  // 0x4d0
        RenderTargetColor mRenderTargetColor1;  // 0x648
        TextureSampler mTextureSampler3;        // 0x7c0
        TextureSampler mTextureSampler4;        // 0x930
        TextureSampler mTextureSampler5;        // 0xaa0
        TextureSampler mTextureSampler6;        // 0xc10
        /// Bit N is set while render target N has been drawn into and still has to have its GPU
        /// cache invalidated.
        u8 mRenderTargetFlags;  // 0xd80
        u8 _d81[0x7];           // 0xd81
        /// The altitude of the view above the center of the earth in km, the earth radius
        /// included, and the vertical component of the direction the view's horizon is in.
        f32 mBakeAltitude;  // 0xd88
        f32 mHorizonDirY;   // 0xd8c
    };
    KSYS_CHECK_SIZE_NX150(Context, 0xd90);

    /// The view independent parameters of the static sky model: the heights and the mie
    /// scattering terms the Rayleigh and mie phases of the sky are computed with.
    struct RenderingParameterStatic {
        /* 0x00 */ f32 mRayleighBaseHeight;
        /* 0x04 */ f32 mMieBaseHeight;
        /* 0x08 */ f32 mMieScatteringCoeff;
        /* 0x0c */ f32 mMieSymmetricalProp;
    };

    /// The parameters the dynamic part of the sky calculation is scaled with.
    struct RenderingParameter {
        /* 0x00 */ f32 mRayleighAmplifier;
        /* 0x04 */ f32 mMieAmplifier;
        /* 0x08 */ f32 mMieSymmetricalProp;
    };

    /// The fog that scatters the sunlight.
    struct ScatterFogParam {
        /* 0x00 */ f32 mNear;
        /* 0x04 */ f32 mFar;
        /* 0x08 */ f32 mDensity;
        /* 0x0c */ f32 mAtten;
        /* 0x10 */ f32 mHorz;
    };

    /// The fog the scene adds on top of the scattering fog.
    struct AdhocFogParam {
        /* 0x00 */ sead::Color4f mColor;
        /* 0x10 */ f32 mNear;
        /* 0x14 */ f32 mFar;
        /* 0x18 */ f32 mAttenGround;
        /* 0x1c */ f32 mAttenSky;
        /* 0x20 */ f32 mAttenMinScaleSky;
    };

    /// The values the bake of a view reports.
    struct BakeInfoParam {
        /* 0x00 */ f32 mBakeAltitude;
        /* 0x04 */ f32 mHorizonDirY;
    };

    /// The parameter object the sky's parameters live in: the atmosphere, the fog, the sun and the
    /// render settings, together with the values the sky derives from them.
    class Parameter : public utl::ParameterObj {
    public:
        Parameter();

        utl::Parameter<s32> mVersion;                    // 0x30
        utl::Parameter<f32> mStaticRayleighBaseHeight;   // 0x50
        sead::Vector3f mScatteringCoeffRayleigh;         // 0x70
        utl::Parameter<f32> mStaticMieBaseHeight;        // 0x80
        utl::Parameter<f32> mStaticMieScatteringCoeff;   // 0xa0
        utl::Parameter<f32> mStaticMieSymmetricalProp;   // 0xc0
        utl::Parameter<f32> mDynamicRayleighAmplifier;   // 0xe0
        utl::Parameter<f32> mDynamicMieSymmetricalProp;  // 0x100
        utl::Parameter<f32> mDynamicMieAmplifier;        // 0x120
        sead::Vector3f mSunDir;                          // 0x140
        u8 _14c[0xc];                                    // 0x14c
        utl::Parameter<sead::Color4f> mDynamicColor;     // 0x158
        u8 _180[0x8];                                    // 0x180
        utl::Parameter<f32> mScatterFogNear;             // 0x188
        utl::Parameter<f32> mScatterFogFar;              // 0x1a8
        utl::Parameter<f32> mScatterFogDensity;          // 0x1c8
        utl::Parameter<f32> mScatterFogAtten;            // 0x1e8
        utl::Parameter<f32> mScatterFogHorz;             // 0x208
        utl::Parameter<f32> mAdhocFogNear;               // 0x228
        utl::Parameter<f32> mAdhocFogFar;                // 0x248
        utl::Parameter<f32> mAdhocFogAttenGround;        // 0x268
        utl::Parameter<f32> mAdhocFogAttenSky;           // 0x288
        utl::Parameter<f32> mAdhocFogAttenMinScaleSky;   // 0x2a8
        utl::Parameter<sead::Color4f> mAdhocFogColor;    // 0x2c8
        utl::Parameter<f32> mRenderSunIntensity;         // 0x2f0
        utl::Parameter<f32> mRenderSunSize;              // 0x310
        utl::Parameter<f32> mRenderSunLerp;              // 0x330
        utl::Parameter<sead::Color4f> mGroundColor;      // 0x350
        utl::Parameter<f32> mAmplifierForEnvMap;         // 0x378
        utl::Parameter<u32> mFlg;                        // 0x398
    };
    KSYS_CHECK_SIZE_NX150(Parameter, 0x3b8);

    Sky();
    virtual ~Sky();

    /// Applies the given parameters to the static sky model; mark_dirty makes the sky mark its
    /// rendering parameters as changed.
    void setRenderingParameterStatic(const RenderingParameterStatic& param, bool mark_dirty);
    /// Applies the given parameters to the dynamic part of the sky calculation.
    void setRenderingParameter(const RenderingParameter& param);

    /// Sets up the shader programs used to render the sky.
    static void setUpShader(ShaderProgramArchive* archive, sead::Heap* heap);

    /// The programs the sky is baked and drawn with, indexed by the program index of the sky
    /// shader archive.
    sead::Buffer<ShaderProgram*> mPrograms;  // 0x1d8

    /// The sizes the sky lookup tables are allocated with: the texture sizes, the number of
    /// altitude and angle samples of the scattering volume and the sizes of the baked tables.
    u32 mTransmittanceWidth;             // 0x1e8
    u32 mTransmittanceHeight;            // 0x1ec
    u32 mIrradianceWidth;                // 0x1f0
    u32 mIrradianceHeight;               // 0x1f4
    u32 mAltitudeSize;                   // 0x1f8
    u32 mSunZenithAngleSize;             // 0x1fc
    u32 mViewZenithAngleSize;            // 0x200
    u32 mSunViewAngleSize;               // 0x204
    u32 mBakedInscatterHeight;           // 0x208
    u32 mBakedInscatterWidth;            // 0x20c
    u32 mBakedRangeTransmittanceWidth;   // 0x210
    u32 mBakedRangeTransmittanceHeight;  // 0x214
    u8 _218[0x30];                       // 0x218

    /// The transmittance table, the scattering volume the precompute pass fills and the
    /// irradiance table.
    TextureSampler mTransmittanceTextureSampler;  // 0x248
    TextureSampler mInscatterTextureSampler;      // 0x3b8
    TextureSampler mIrradianceTextureSampler;     // 0x528

    /// One context per view.
    sead::Buffer<Context> mContexts;  // 0x698
    u8 _6a8[0x10];                    // 0x6a8

    /// The parameter object that is registered with the parameter list under the name "sky".
    Parameter mParam;  // 0x6b8

    /// The flags that select the parts of the sky that are baked and drawn.
    u32 mFlags;  // 0xa70

    /// The parameters the sky's rendering parameters are read from and copied into mParam on read.
    utl::Parameter<f32> mRayleighBaseHeight;           // 0xa74
    utl::Parameter<f32> mMieBaseHeight;                // 0xa94
    utl::Parameter<f32> mMieScatteringCoeff;           // 0xab4
    utl::Parameter<f32> mMieSymmetricalProp;           // 0xad4
    utl::Parameter<f32> mRayleighAmplifierRendering;   // 0xaf4
    utl::Parameter<f32> mMieSymmetricalPropRendering;  // 0xb14
    utl::Parameter<f32> mMieAmplifierRendering;        // 0xb34
    utl::Parameter<sead::Color4f> mSunColor;           // 0xb54

    u8 _b7c[0x2fc];  // 0xb7c

    /// The page the sky's debug textures are registered with.
    utl::DebugTexturePage* mDebugTexturePage;  // 0xe78
};
KSYS_CHECK_SIZE_NX150(Sky, 0xe80);

static_assert(offsetof(Sky, mTransmittanceTextureSampler) == 0x248);
static_assert(offsetof(Sky, mInscatterTextureSampler) == 0x3b8);
static_assert(offsetof(Sky, mIrradianceTextureSampler) == 0x528);
static_assert(offsetof(Sky, mContexts) == 0x698);
static_assert(offsetof(Sky, mParam) == 0x6b8);
static_assert(offsetof(Sky::Parameter, mScatteringCoeffRayleigh) == 0x70);
static_assert(offsetof(Sky::Parameter, mSunDir) == 0x140);
static_assert(offsetof(Sky::Parameter, mDynamicColor) == 0x158);

}  // namespace pfx
}  // namespace agl
