#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::cull {
class ViewFrustumCulling;
}

namespace agl::sdw {

/// The shadow pre-pass. It renders the shadow casters into per-view buffers and feeds the result
/// to the shadow map of the main pass.
class ShadowPrePass : public sead::hostio::Node, public utl::IParameterIO {
public:
    /// The shadow pre-pass resources of one view.
    class Context {
    public:
        Context();
        ~Context();

        UniformBlock mUniformBlock;  // 0x000
        TextureSampler mSampler0;    // 0x078
        TextureSampler mSampler1;    // 0x1e8
        TextureSampler mSampler2;    // 0x358
        TextureSampler mSampler3;    // 0x4c8
        /// The full resolution light buffer of the view.
        TextureData* mLightBuffer;        // 0x638
        RenderBuffer mRenderBuffer0;      // 0x640
        RenderTargetColor mTargetColor0;  // 0x6a8
        TextureSampler mSampler4;         // 0x820
        /// The temporary light buffer of the view.
        TextureData* mLightBufferTemp;    // 0x990
        RenderBuffer mRenderBuffer1;      // 0x998
        RenderTargetColor mTargetColor1;  // 0xa00
        RenderTargetDepth mTargetDepth0;  // 0xb78
        TextureSampler mSampler5;         // 0xcf0
        TextureSampler mSampler6;         // 0xe60
        /// The half resolution temporary light buffers of the view.
        TextureData* mHalfLightBufferTemp[2];  // 0xfd0
        RenderBuffer mRenderBuffer2;           // 0xfe0
        RenderBuffer mRenderBuffer3;           // 0x1048
        RenderTargetColor mTargetColor2;       // 0x10b0
        RenderTargetColor mTargetColor3;       // 0x1228
        RenderBuffer mRenderBuffer4;           // 0x13a0
        RenderTargetColor mTargetColor4;       // 0x1408
        RenderTargetDepth mTargetDepth1;       // 0x1580
        TextureSampler mSampler;               // 0x16f8

        /// Set while the shadow buffer has to be rebuilt.
        bool mShadowBufferDirty;  // 0x1868
        /// Set after the shadow buffer has been released.
        bool mShadowBufferReleased;  // 0x1869
        /// The settings the current shadow buffer was created with.
        u32 mShadowBufferKey;  // 0x186c
        /// The reciprocal of the shadow buffer size.
        f32 mInvShadowWidth;   // 0x1870
        f32 mInvShadowHeight;  // 0x1874
        /// The static depth shadow samplers the renderer provides.
        TextureSampler* mpDepthSampler0;  // 0x1878
        TextureSampler* mpDepthSampler1;  // 0x1880
        /// The half field of view and aspect of the view's shadow frustum.
        f32 mShadowTanHalfFovY;  // 0x1888
        f32 mShadowAspect;       // 0x188c
        /// The scale the shadow buffer resolution is multiplied with.
        f32 mShadowBufferScale;  // 0x1890
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x1898);

    ShadowPrePass();
    ~ShadowPrePass() override;

    /// Allocates the per-cascade contexts and declares the shadow pre-pass uniform block layout.
    void initialize(s32 cascade_num, sead::Heap* heap);
    /// Switches the uniform block of every cascade to the other view index.
    void calc();

    /// The resolution mode of the shadow pre-pass; 1 draws it at half resolution.
    s32 getResolutionMode() const { return mResolutionMode.ref(); }

    /// Whether the decal AO is drawn into the shadow buffer.
    bool isUseDecalAo() const { return mIsUseDecalAo.ref(); }

    /// The data of @a cascade_index; cascades past the end use the first entry.
    const Context& getView(s32 cascade_index) const {
        return static_cast<u32>(cascade_index) < static_cast<u32>(mViews.size()) ?
                   *mViews.unsafeGet(cascade_index) :
                   mViews.front();
    }

private:
    sead::Buffer<Context> mViews;  // 0x1d8
    /// Bit 0 enables the static depth shadow the renderer provides.
    u32 mFlags;                               // 0x1e8
    utl::DebugTexturePage mDebugTexturePage;  // 0x1f0
    utl::ParameterObj mParamObj;              // 0x430

    utl::Parameter<bool> mIsEnable;                  // 0x460
    utl::Parameter<s32> mResolutionMode;             // 0x480
    utl::Parameter<s32> mScreenSpaceBlurType;        // 0x4a0
    utl::Parameter<s32> mScreenSpaceBlurWidth;       // 0x4c0
    utl::Parameter<s32> mScreenSpaceBlurRepNum;      // 0x4e0
    utl::Parameter<f32> mPcfWidth;                   // 0x500
    utl::Parameter<bool> mIsUseStaticDepthShadow;    // 0x520
    utl::Parameter<bool> mIsUseDecalAo;              // 0x540
    utl::Parameter<bool> mIsUseDecalTrailSigned;     // 0x560
    utl::Parameter<bool> mIsUseFarFade;              // 0x580
    utl::Parameter<f32> mDynamicShadowFarFadeStart;  // 0x5a0
    utl::Parameter<f32> mDynamicShadowFarFadeEnd;    // 0x5c0
    utl::Parameter<f32> mStaticShadowFarFadeStart;   // 0x5e0
    utl::Parameter<f32> mStaticShadowFarFadeEnd;     // 0x600
    utl::Parameter<bool> mIsUseDepth2Normal;         // 0x620
    utl::Parameter<bool> mIsUseDepth2NormalBlur;     // 0x640
    utl::Parameter<f32> mNormal2ShadowRatio;         // 0x660
    utl::Parameter<f32> mNormal2ShadowMul;           // 0x680
    utl::Parameter<f32> mFaceNormalBias;             // 0x6a0
    utl::Parameter<bool> mIsUseMipLevelBlur;         // 0x6c0
    utl::Parameter<bool> mIsUseMipLevelBlurReduce;   // 0x6e0
    utl::Parameter<s32> mMipBlurWidth;               // 0x700
    utl::Parameter<s32> mMipBlurRepNum;              // 0x720
    utl::Parameter<bool> mIsUsePreCombSsao;          // 0x740
    utl::Parameter<bool> mIsUseFarDepthTest;         // 0x760
    utl::Parameter<f32> mIsFarDepthTestDist;         // 0x780
    utl::Parameter<s32> mIsPcfShaderType;            // 0x7a0
    utl::Parameter<s32> mIsPcfSampleNum;             // 0x7c0

    /// A pcf sample count that overrides the parameter when non-zero.
    s32 mPcfSampleNum;  // 0x7e0
    /// The scale applied to the shadow matrices; all ones by default.
    sead::Vector4f mScale;  // 0x7e4
    /// Toggles the uniform block view index every frame.
    u8 mViewIndexToggle;  // 0x7f4
};
KSYS_CHECK_SIZE_NX150(ShadowPrePass, 0x7f8);

}  // namespace agl::sdw
