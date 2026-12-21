#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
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
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Camera;
class Heap;
class Projection;
}  // namespace sead

namespace agl::lght {

/// The local (screen space) reflection of the scene. Every view it is created with gets its own
/// context, which renders the reflection into a color buffer and hands the sampler the models read
/// the reflection with to the renderer.
// The remaining nested classes are not modelled yet.
class LocalReflection : public agl::utl::IParameterIO, public sead::hostio::Node {
public:
    class Context;

    /// One mip level of a reflection color buffer.
    class ColorBufferMip {
    public:
        ColorBufferMip() = default;
        virtual ~ColorBufferMip();

        /// Releases the color buffer and the GPU memory that belongs to it. The destructor only
        /// releases; this leaves the mip empty.
        void release() {
            if (mColorBufferMem.isValid()) {
                mColorBufferMem.deleteGPUMemBlock();
                mColorBufferMem.invalidate();
                if (mColorBuffer != nullptr) {
                    delete mColorBuffer;
                    mColorBuffer = nullptr;
                }
            } else if (mColorBuffer != nullptr) {
                utl::DynamicTextureAllocator::instance()->free(mColorBuffer);
                mColorBuffer = nullptr;
            }

            mDepthBufferMem.invalidate();
        }

        /// The allocate type the color buffer is allocated with: the per-context allocator (0) or
        /// the context-less allocator the history buffer of a view is taken from (1).
        u8 mAllocateType = 0;                 // 0x08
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

        /// The index of the view the context belongs to.
        u32 mViewIndex;  // 0x000
        /// Set once the context has been prepared by LocalReflection::initialize.
        u8 mIsInitialized;  // 0x004
        /// Toggles between the two temporal buffers of the view.
        u8 mToggleIndex;  // 0x005
        /// Selects one of the four ray jitter offsets of the view.
        u8 mJitterIndex;  // 0x006
        /// The ray jitter offset that is applied to the rays of the current frame.
        sead::Vector2f mJitterOffset;  // 0x008
        /// The reflection color buffer the reflection shader samples.
        TextureSampler mSampler0;  // 0x010
        TextureSampler mSampler1;  // 0x180
        TextureSampler mSampler2;  // 0x2f0
        TextureSampler mSampler3;  // 0x460
        /// The reflection result the renderer samples; it is clamped to the reflection mip count.
        TextureSampler mSampler4;  // 0x5d0
        /// When set, it replaces the pre-color buffer as the reflection source and the pre-color
        /// pass is skipped.
        TextureData* mpOverrideColorBuffer;  // 0x740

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
        /// The view, camera and reflection blocks of the view.
        UniformBlock mUniformBlocks[5];  // 0x1078
        /// The blocks of the filter passes. They share one declaration: a vector and a texel size.
        UniformBlock mFilterBlocks[7];  // 0x12d0
        /// The blocks of the depth min-max chain and of the view's depth setup.
        UniformBlock mDepthBlocks[5];  // 0x1618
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
    KSYS_CHECK_SIZE_NX150(SystemParameter, 0x678);

    LocalReflection();
    ~LocalReflection() override;

    /// Creates the context of every view and the reflection resources that are shared by them.
    void initialize(s32 view_num, sead::Heap* heap);
    /// Releases the contexts and the GPU memory of the jitter texture.
    void finalize();

    /// Forces the parameters that the parameter archive must not override.
    void postRead_() override;

    /// Sets the view up for a frame: the ray jitter, the temporal buffer the view renders into and
    /// the view matrices and values the reflection passes read.
    void calcView(s32 view_index, const sead::Camera& camera, const sead::Projection& projection);

    /// Draws the screen space reflection of a view: every pass writes into the color buffer
    /// members of the view's context. \a depth_buffer is the depth buffer of the scene, and
    /// \a mask_buffer and \a normal_buffer are the buffers the game renders the scene with (null
    /// while the reflection has to build its own).
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              const TextureData& depth_buffer, const TextureData* mask_buffer,
              const TextureData* normal_buffer, bool force_depth_normal);

private:
    /// Computes the normal and the point of the plane the reflection is mirrored across.
    void getPlaneParam_(sead::Vector4f* plane_normal, sead::Vector4f* plane_point,
                        const sead::Camera& camera) const;

    /// Creates the texture the reflection rays are jittered with and the GPU memory it lives in.
    void initializeJitteredTextures_(sead::Heap* heap);

    /// Copies the depth buffer of a view into its linear depth buffer.
    void copyLinearDepthBuffer_(DrawContext* draw_context, s32 view_index,
                                const TextureData& depth_buffer);
    /// Builds the normal buffer of a view out of its linear depth buffer.
    void doDepthToNormalFilter_(DrawContext* draw_context, u32 view_index,
                                const TextureData& depth_buffer) const;
    /// Builds the min-max depth chain the ray march of a view marches through.
    void doDepthMinMaxFilter_(DrawContext* draw_context, u32 view_index,
                              const TextureData& depth_buffer) const;
    /// Draws the mask that limits the reflection pass to the pixels that reflect.
    void doReflectionMask_(DrawContext* draw_context, u32 view_index,
                           const TextureData& depth_buffer, const TextureData& normal_buffer,
                           const TextureData* mask_buffer, u32 normal_mode) const;
    /// Draws the reflection of a view into the color buffer its sampler reads.
    void doReflection_(DrawContext* draw_context, s32 view_index, const TextureData& pre_color,
                       const TextureData& depth_buffer, const TextureData& normal_buffer,
                       u32 normal_mode) const;
    /// Copies the reflection of a view into the history buffer the temporal filter reads.
    void copyToHistoryReflectionBuffer_(DrawContext* draw_context, TextureData* history_buffer,
                                        u32 view_index, const TextureData& reflection);
    /// Blurs the reflection buffer of a view.
    void doReflectionBufferBlur_(DrawContext* draw_context, u32 view_index) const;

    mutable sead::Buffer<Context> mContexts;  // 0x1d8
    UserParameter mUserParameter;             // 0x1e8
    SystemParameter mSystemParameter;         // 0x2f8
    TextureData mJitterTextureData;           // 0x970
    TextureSampler mJitterTextureSampler;     // 0xa98
    GPUMemAddrBase mJitterTextureMemAddr;     // 0xc08
    // Only the constructor initialises these four members; no decompiled code reads them yet.
    u32 mJitterTexelNum = 0;                              // 0xc20
    sead::Vector3f mJitterCenter = sead::Vector3f::zero;  // 0xc24
    f32 mJitterRange = 10.0f;                             // 0xc30
    f32 mJitterStep = 0.1f;                               // 0xc34
    utl::DebugTexturePage mDebugTexturePage;              // 0xc38
    /// Enables the mip filtering of the linear depth sampler of the reflection.
    bool mUseDepthMipFilter = false;  // 0xe78
};
KSYS_CHECK_SIZE_NX150(LocalReflection, 0xe80);

}  // namespace agl::lght
