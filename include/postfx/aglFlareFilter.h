#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglViewFrustumCulling.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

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

    friend class FlareFilter;
};

static_assert(sizeof(FlareFilterParameter) == 0x1b0);

/// The lens flare post effect.
class FlareFilter : public utl::ContextParameterBuffer<FlareFilter, FlareFilterParameter>,
                    public utl::IParameterIO,
                    public sead::hostio::Node {
public:
    /// One render target that a flare texture is referred into.
    class Tex {
    public:
        void refer(DrawContext* draw_context, const TextureData* texture_data) const;

        mutable const TextureData* mTextureData = nullptr;  // 0x000
        mutable TextureSampler mTextureSampler;             // 0x008
        mutable RenderBuffer mRenderBuffer;                 // 0x178
        mutable RenderTargetColor mRenderTargetColor;       // 0x1e0
        mutable RenderTargetDepth mRenderTargetDepth;       // 0x358
        mutable sead::Viewport mViewport;                   // 0x4d0
        mutable u32 mWidth;                                 // 0x4f8
        mutable u32 mHeight;                                // 0x4fc
        /// Whether mTextureData is a texture this effect allocated and has to free.
        mutable bool mIsValid = false;  // 0x500
        mutable bool mIsDepth = false;  // 0x501
        /// Whether the texture is a reduced buffer.
        mutable bool mIsReduce = false;  // 0x502
        u8 _503[0x508 - 0x503];          // 0x503
    };

    KSYS_CHECK_SIZE_NX150(Tex, 0x508);

    /// One view's worth of flare textures.
    class Context : public cull::ViewFrustumCulling {
    public:
        Context();
        ~Context();

        // The flare render targets are embedded in the context, so there is nothing to allocate.
        void initialize(sead::Heap*) {}

        Tex mTex[6];  // 0x238
    };

    KSYS_CHECK_SIZE_NX150(Context, 0x2068);

    FlareFilter();
    ~FlareFilter();

    void initialize(s32 context_num, sead::Heap* heap);

    /// Empty in the original; the flare is calculated while the views are drawn.
    void calc();
    /// Keeps the frustum the given view is drawn with; a view index of -1 stands for all views.
    void calcView(s32 view_index, const cull::ViewFrustumCulling& frustum);

    /// Empty in the original; the frustum data is uploaded per view.
    void calcGPU() const;

    /// Empty in the original; the frustum data is uploaded per view.
    void calcViewGPU(s32 view_index) const;

    /// Draws the flare of one view. texture_data is the scene the flare is composed against and
    /// render_buffer is the target it is drawn into.
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              const sead::Viewport& viewport, const TextureData& texture_data, s32 reduce_num,
              s32 blur_num) const;

    /// Renders the flare into the flare buffer of the given view.
    void drawToFlareBuffer(DrawContext* draw_context, s32 view_index,
                           const TextureData& texture_data, s32 reduce_num, s32 blur_num) const;

    /// Releases the flare buffer of the given view.
    void releaseFlareBuffer(s32 view_index) const;

    /// Empty in the original; the flare buffer is not visualised.
    void drawDebug(DrawContext* draw_context, s32 view_index) const;

private:
    /// Copies src into dst, optionally tinted and flipped. alpha and scale are shader parameters.
    void drawCopy_(DrawContext* draw_context, const Tex& dst, const Tex& src, bool flip_x,
                   bool flip_y, bool tint, f32 alpha, f32 scale, const sead::Color4f& color) const;
    /// Blurs src into dst with the blur shader variation the given quality and the two boolean
    /// macro switches select. scale is a shader parameter.
    void drawBlur_(DrawContext* draw_context, const Tex& dst, const Tex& src, s32 quality,
                   bool macro1_on, bool macro3_on, f32 scale, const sead::Color4f& color) const;

    /// Whether the effect is applied at all.
    utl::Parameter<bool> mEnable;  // 0x3e8
    u32 mFlags = 0;                // 0x408
    /// The contexts whose flare textures are released when the effect is destroyed.
    utl::ContextBuffer mWorkContexts;  // 0x410
    /// The graphics state the flare is rendered with.
    sead::GraphicsContext mFlareGraphicsContext;  // 0x420
    /// The graphics state the flare is composited with.
    sead::GraphicsContext mCompositeGraphicsContext;  // 0x494
    utl::DebugTexturePage mDebugTexturePage;          // 0x508
};

KSYS_CHECK_SIZE_NX150(FlareFilter, 0x748);

}  // namespace pfx
}  // namespace agl
