#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglViewFrustumCulling.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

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

/// The glare post effect.
class GlareFilter : public utl::ContextParameterBuffer<GlareFilter, GlareFilterParameter> {
public:
    /// One render target a glare texture is referred into.
    class Tex {
    public:
        void refer(DrawContext* draw_context, const TextureData* texture_data) const;
        void allocNext(DrawContext* draw_context) const;

        mutable const TextureData* mTextureData = nullptr;      // 0x000
        mutable TextureSampler mTextureSampler;                 // 0x008
        mutable RenderBuffer mRenderBuffer;                     // 0x178
        mutable RenderTargetColor mRenderTargetColor;           // 0x1e0
        mutable RenderTargetDepth mRenderTargetDepth;           // 0x358
        mutable sead::Viewport mViewport;                       // 0x4d0
        mutable u32 mWidth = 0;                                 // 0x4f8
        mutable u32 mHeight = 0;                                // 0x4fc
        const char* mName = "";                                 // 0x500
        mutable const TextureData* mPrevTextureData = nullptr;  // 0x508
        mutable bool mIsValid = false;                          // 0x510
        mutable bool mIsDepth = false;                          // 0x511
        mutable bool mIsReduce = false;                         // 0x512
    };

    /// One view's worth of glare render targets.
    class Context : public cull::ViewFrustumCulling {
    public:
        Context();
        ~Context();

        /// Builds the per-context anamorphic smear textures. Inlined into the shared context
        /// buffer setup because it is called once per context there.
        KSYS_ALWAYS_INLINE void initialize(sead::Heap* heap) {
            mIsDirty = false;
            mAnamorphicTex.tryAllocBuffer(cAnamorphicTexNum, heap);
        }

    public:
        /// Cleared when the view changes and before the anamorphic textures are built.
        // NOTE: aligned to 8 bytes so it sits at the end of the frustum, whose three trailing
        // padding bytes this tree's frustum model lets the derived members reuse.
        alignas(8) bool mIsDirty;  // 0x238

    private:
        /// Number of anamorphic smear textures one context builds.
        static const s32 cAnamorphicTexNum = 10;

        Tex mTexSeed;                      // 0x240
        Tex mTexGlare;                     // 0x758
        sead::Buffer<Tex> mAnamorphicTex;  // 0xc70
        Tex mTexMerge;                     // 0xc80
        Tex mTexWork;                      // 0x1198
        Tex mTexDepth;                     // 0x16b0
    };

    GlareFilter();
    ~GlareFilter();

    /// Empty in the original; the seeds are calculated while the views are drawn.
    void calc();
    /// Keeps the frustum the given view is drawn with; a view index of -1 stands for all views.
    void calcView(s32 view_index, const cull::ViewFrustumCulling& frustum);

    /// Empty in the original; the frustum data is uploaded per view.
    void calcGPU() const;

    sead::Buffer<Context> mContexts;                         // 0x1a8
    sead::Buffer<GlareFilterParameter*> mContextParameters;  // 0x1b8
    sead::Buffer<GlareFilterParameter> mParameterBuffer;     // 0x1c8

    /// The parameter IO that holds the parameter object of the effect.
    utl::IParameterIO mParameterIO;  // 0x1d8
    /// The hostio node of the effect.
    sead::hostio::Node mNode;  // 0x3a8

    /// Whether the effect is applied at all; the calc and draw paths return early while it is
    /// clear.
    utl::Parameter<bool> mEnable;  // 0x3b0
};

}  // namespace pfx
}  // namespace agl
