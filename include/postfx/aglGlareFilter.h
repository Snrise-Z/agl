#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglViewFrustumCulling.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class ShaderProgram;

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

    friend class GlareFilter;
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
        mutable const char* mName = "";                         // 0x500
        mutable const TextureData* mPrevTextureData = nullptr;  // 0x508
        mutable bool mIsValid = false;                          // 0x510
        mutable bool mIsDepth = false;                          // 0x511
        mutable bool mIsReduce = false;                         // 0x512
    };

    /// One glare source, i.e. one light that is drawn as a glare pattern into the seed buffer.
    struct GlareSeed {
        /// The uniform block of every view the seed is uploaded to.
        sead::Buffer<UniformBlock> mUniformBlocks;  // 0x00
        u32 _10;                                    // 0x10
        /// The world-space position the glare is emitted from.
        sead::Vector3f mPosition;  // 0x14
        /// The colour the glare is drawn with.
        sead::Color4f mColor;  // 0x20
        /// The pattern the seed is drawn with; 0 is drawn as a quad, 1 as a sphere.
        s32 mGlareShape;  // 0x30
        u8 _34[0xc];      // 0x34
        /// The radius of the glare source.
        f32 mRadius;  // 0x40
        u8 _44[0xc];  // 0x44
    };
    KSYS_CHECK_SIZE_NX150(GlareSeed, 0x50);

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

        friend class GlareFilter;
    };

    GlareFilter();
    ~GlareFilter();

    /// Empty in the original; the seeds are calculated while the views are drawn.
    void calc();
    /// Keeps the frustum the given view is drawn with; a view index of -1 stands for all views.
    void calcView(s32 view_index, const cull::ViewFrustumCulling& frustum);

    /// Empty in the original; the frustum data is uploaded per view.
    void calcGPU() const;

    /// Draws the glare of one view into its glare buffers. texture_data is the depth texture of
    /// the scene the glare is composed against, or nullptr to render against render_buffer's own
    /// depth target.
    void drawToGlareBuffer(DrawContext* draw_context, s32 view_index,
                           const RenderBuffer& render_buffer, const sead::Viewport& viewport,
                           const TextureData* texture_data) const;

    /// Draws the debug visualisation of the glare sources of the given view.
    void drawDebug(DrawContext* draw_context, s32 view_index) const;

    /// Releases the glare buffer of the given view.
    void releaseGlareBuffer(s32 view_index) const;

private:
    /// Blurs src into dst with the blur shader variation the given quality, the two boolean
    /// switches and the tint select. offset_scale is a shader parameter and a quality of -1
    /// selects the highest one.
    void drawBlur_(DrawContext* draw_context, const Tex& dst, const Tex& src, f32 offset_scale,
                   s32 quality, bool a, const sead::Color4f& color, bool b) const;
    /// Draws src into the depth target of dst with the depth pass shader.
    void drawDepth_(DrawContext* draw_context, const Tex& dst, const Tex& src) const;
    /// Clears tex to the given colour.
    void drawClear_(DrawContext* draw_context, const Tex& tex, const sead::Color4f& color) const;
    /// Draws the seeds of one view into the seed buffer tex.
    void drawSeed_(DrawContext* draw_context, s32 view_index, const Tex& tex) const;
    /// Draws the anamorphic smear of one view into the glare buffer of its context. A clear
    /// graphics context is used for the final blend when use_clear_graphics_context is set.
    void drawAnamorphic_(DrawContext* draw_context, s32 view_index, const Context& context,
                         const sead::Color4f& color, bool use_clear_graphics_context) const;

public:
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

    /// Whether the glare sources are drawn for debugging.
    bool mIsDebugDraw;  // 0x3d0
    u8 _3d1[0x17];      // 0x3d1

    /// The glare sources; gsys fills the first mGlareNum entries.
    sead::Buffer<GlareSeed> mSeeds;  // 0x3e8
    /// The number of glare sources in mSeeds that are drawn.
    s32 mGlareNum;  // 0x3f8

    // NOTE: sead::GraphicsContext is 0x78 bytes in this tree while the original's is 0x74, so the
    // second and third contexts sit four and eight bytes further along than in the original
    // binary. The offsets below are the ones this tree compiles to; the original binary's offset
    // follows in parentheses.

    /// The graphics state the depth pass is drawn with.
    sead::GraphicsContext mDepthGraphicsContext;  // 0x3fc
    /// The graphics state the clears and the lag blur are drawn with.
    sead::GraphicsContext mClearGraphicsContext;  // 0x474 (original: 0x470)
    /// The graphics state the accumulation blur is drawn with.
    sead::GraphicsContext mBlurGraphicsContext;  // 0x4ec (original: 0x4e4)
};

static_assert(offsetof(GlareFilter, mSeeds) == 0x3e8);
static_assert(offsetof(GlareFilter, mDepthGraphicsContext) == 0x3fc);

}  // namespace pfx
}  // namespace agl
