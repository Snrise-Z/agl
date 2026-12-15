#pragma once

#include <basis/seadTypes.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglViewFrustumCulling.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterObj.h"

namespace agl::lght {

// TODO: the remaining nested classes are not modelled yet.
class LocalReflection {
public:
    class Context;

    /// One mip level of a reflection color buffer.
    class ColorBufferMip {
    public:
        ColorBufferMip() = default;
        virtual ~ColorBufferMip();

        u8 _08 = 0;                           // 0x08
        TextureData* mColorBuffer = nullptr;  // 0x10
        GPUMemAddrBase mColorBufferMem;       // 0x18
        u8 _30[0x18] = {};                    // 0x30
        GPUMemAddrBase mDepthBufferMem;       // 0x48
    };
    KSYS_CHECK_SIZE_NX150(ColorBufferMip, 0x60);

    /// The per-view reflection rendering state.
    class Context {
    public:
        Context();
        ~Context();

        u32 _0;                    // 0x000
        u16 _4;                    // 0x004
        u8 _6;                     // 0x006
        sead::Vector2f _8;         // 0x008
        TextureSampler mSampler0;  // 0x010
        TextureSampler mSampler1;  // 0x180
        TextureSampler mSampler2;  // 0x2f0
        TextureSampler mSampler3;  // 0x460
        TextureSampler mSampler4;  // 0x5d0
        u64 _740;                  // 0x740

        RenderBuffer mRenderBuffer;                    // 0x748
        RenderTargetColor mRenderTargetColor;          // 0x7b0
        RenderTargetDepth mRenderTargetDepth;          // 0x928
        ColorBufferMip mColorBufferMip0;               // 0xaa0
        ColorBufferMip mColorBufferMip1;               // 0xb00
        ColorBufferMip mColorBufferMip2;               // 0xb60
        ColorBufferMip mColorBufferMip3;               // 0xbc0
        ColorBufferMip mColorBufferMip4;               // 0xc20
        ColorBufferMip mColorBufferMip5;               // 0xc80
        ColorBufferMip mColorBufferMip6;               // 0xce0
        ColorBufferMip mColorBufferMip7;               // 0xd40
        ColorBufferMip mColorBufferMip8;               // 0xda0
        cull::ViewFrustumCulling mViewFrustumCulling;  // 0xe00
        sead::Matrix44f mViewProjectionMatrix;         // 0x1038
        UniformBlock mUniformBlock0;                   // 0x1078
        UniformBlock mUniformBlock1;                   // 0x10f0
        UniformBlock mUniformBlock2;                   // 0x1168
        UniformBlock mUniformBlock3;                   // 0x11e0
        UniformBlock mUniformBlock4;                   // 0x1258
        UniformBlock mUniformBlock5;                   // 0x12d0
        UniformBlock mUniformBlock6;                   // 0x1348
        UniformBlock mUniformBlock7;                   // 0x13c0
        UniformBlock mUniformBlock8;                   // 0x1438
        UniformBlock mUniformBlock9;                   // 0x14b0
        UniformBlock mUniformBlock10;                  // 0x1528
        UniformBlock mUniformBlock11;                  // 0x15a0
        UniformBlock mUniformBlock12;                  // 0x1618
        UniformBlock mUniformBlock13;                  // 0x1690
        UniformBlock mUniformBlock14;                  // 0x1708
        UniformBlock mUniformBlock15;                  // 0x1780
        UniformBlock mUniformBlock16;                  // 0x17f8
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x1870);

    /// The reflection parameters exposed to the game's parameter system.
    class UserParameter : public agl::utl::IParameterObj {
    public:
        UserParameter();
        ~UserParameter() override;

        agl::utl::Parameter<bool> mEnable;                    // 0x30
        agl::utl::Parameter<bool> mEnablePlanarReflection;    // 0x50
        agl::utl::Parameter<f32> mPlaneYHeight;               // 0x70
        agl::utl::Parameter<bool> mEnableReflColor;           // 0x90
        agl::utl::Parameter<bool> mUseRGBA8ReflectionBuffer;  // 0xb0
        agl::utl::Parameter<bool> mUsePreColorBufferReduce;   // 0xd0
        agl::utl::Parameter<bool> mUsePreColorBufferBlur;     // 0xf0
    };
    KSYS_CHECK_SIZE_NX150(UserParameter, 0x110);

    class SystemParameter : public agl::utl::IParameterObj {
    public:
        SystemParameter();
        ~SystemParameter() override;

        agl::utl::Parameter<f32> mReflectionIntensity;      // 0x30
        agl::utl::Parameter<f32> mReflectionRenderScale;    // 0x50
        agl::utl::Parameter<s32> mRaymarchLinear;           // 0x70
        agl::utl::Parameter<s32> mRaymarchIter;             // 0x90
        agl::utl::Parameter<bool> mEnableMaskPass;          // 0xb0
        agl::utl::Parameter<bool> mEnableReflectCache;      // 0xd0
        agl::utl::Parameter<bool> mEnableHiZ;               // 0xf0
        agl::utl::Parameter<bool> mEnableRoughness;         // 0x110
        agl::utl::Parameter<f32> mRoughnessThre;            // 0x130
        agl::utl::Parameter<bool> mEnableReverseReproj;     // 0x150
        agl::utl::Parameter<bool> mEnableReflectionUv;      // 0x170
        agl::utl::Parameter<bool> mEnableReflectionWeight;  // 0x190
        agl::utl::Parameter<f32> mOccScale;                 // 0x1b0
        agl::utl::Parameter<sead::Vector4f> mReprojParam;   // 0x1d0
        agl::utl::Parameter<s32> mReduceFilter;             // 0x1f8
        agl::utl::Parameter<bool> mEnableGausianBlur;       // 0x218
        agl::utl::Parameter<s32> mGaussianType;             // 0x238
        agl::utl::Parameter<s32> mBlurKernelType2;          // 0x258
        agl::utl::Parameter<bool> mUseDepthLinearFilter;    // 0x278
        agl::utl::Parameter<f32> mFilterParam0;             // 0x298
        agl::utl::Parameter<f32> mFilterParam1;             // 0x2b8
        agl::utl::Parameter<f32> mFilterParam2;             // 0x2d8
        agl::utl::Parameter<f32> mFilterParam3;             // 0x2f8
        agl::utl::Parameter<bool> mDepthFilterLinear;       // 0x318
        agl::utl::Parameter<s32> mFilterNum;                // 0x338
        agl::utl::Parameter<bool> mEnablePullLinear;        // 0x358
        agl::utl::Parameter<bool> mEnablePushLinear;        // 0x378
        agl::utl::Parameter<bool> mEnableReverseFilter;     // 0x398
        agl::utl::Parameter<bool> mForceDepth2Normal;       // 0x3b8
        agl::utl::Parameter<f32> mNormalBufferScale;        // 0x3d8
        agl::utl::Parameter<bool> mEnableDepthMinMax;       // 0x3f8
        agl::utl::Parameter<s32> mDepthMinMaxMipNum;        // 0x418
        agl::utl::Parameter<f32> mDepthMinMaxThre;          // 0x438
        agl::utl::Parameter<s32> mReflectionMipNum;         // 0x458
        agl::utl::Parameter<s32> mNormalTextureMode;        // 0x478
        agl::utl::Parameter<f32> mDepthHitThre;             // 0x498
        agl::utl::Parameter<f32> mDepthHitEndThre;          // 0x4b8
        agl::utl::Parameter<f32> mDepthHitBeginDst;         // 0x4d8
        agl::utl::Parameter<f32> mRayMarchScale;            // 0x4f8
        agl::utl::Parameter<f32> mMaxViewDistance;          // 0x518
        agl::utl::Parameter<f32> mViewDistancePow;          // 0x538
        agl::utl::Parameter<bool> mEnableRayJitter;         // 0x558
        agl::utl::Parameter<s32> mRayMarchLoopType;         // 0x578
        agl::utl::Parameter<bool> mEnableTempFilter;        // 0x598
        agl::utl::Parameter<f32> mWeightScale;              // 0x5b8
        agl::utl::Parameter<f32> mPreBlendWeight;           // 0x5d8
        agl::utl::Parameter<f32> mF0;                       // 0x5f8
        agl::utl::Parameter<f32> mFresnelThre;              // 0x618
        // The original constructor leaves this parameter default-constructed.
        agl::utl::Parameter<f32> _638;                   // 0x638
        agl::utl::Parameter<f32> mMaskNormalWeightThre;  // 0x658
    };
};

}  // namespace agl::lght
