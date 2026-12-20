#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include <prim/seadDelegate.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglShaderStorageBlock.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class ShaderProgram;

namespace pfx {

/// Anti-aliasing post effect.
class FilterAA : public utl::IParameterIO, public sead::hostio::Node {
public:
    /// The arguments initialize() takes.
    struct InitializeArg {
        /// The number of contexts to create and of debug textures to set up.
        s32 mContextNum;  // 0x00
        /// The byte size of every history buffer. The history buffers are left unallocated while
        /// this is zero.
        u32 mHistoryBufferSize;  // 0x04
        /// The number of history buffers every context allocates.
        s32 mHistoryBufferNum;  // 0x08
        /// Whether the SMAA area and search resource textures are allocated.
        bool mAllocSMAAResourceTextures;  // 0x0c
    };
    KSYS_CHECK_SIZE_NX150(InitializeArg, 0x10);

    /// The draw arguments every pass of the effect takes.
    struct DrawArg {
        /// The render buffer the effect is drawn into.
        const RenderBuffer* mRenderBuffer;  // 0x00
        /// The viewport the effect is drawn with.
        const sead::Viewport* mViewport;  // 0x08
        /// The colour the anti-aliasing is applied to.
        const TextureSampler* mColorSampler;  // 0x10
        /// The depth the reprojection samples; unused while mUseNormalizedLinearDepth is set.
        const TextureSampler* mDepthSampler;  // 0x18
        /// Whether the depth sampler holds a normalized linear depth.
        bool mUseNormalizedLinearDepth;  // 0x20
        /// The normals the reprojection samples.
        const TextureSampler* mNormalSampler;  // 0x28
        /// Whether the anti-aliased colour is blended with the previous frame: the pass reads the
        /// context's history buffer and the result is copied back into it. Not read by the FXAA
        /// pass itself.
        bool mEnableTemporalAA;  // 0x30
        /// A luminance map to use instead of rendering one; when null the pass renders it.
        const TextureData* mLuminanceTextureData;  // 0x38
        /// The texture the SMAA resolve samples to reproject the previous frame. Whether it is
        /// set selects the reprojection variation of the resolve program. Not read by the FXAA
        /// pass.
        const TextureData* mSmaaReprojectionTextureData;  // 0x40
        /// The reprojection value the SMAA resolve reads through its uniform block together with
        /// its reciprocal. Not read by the FXAA pass.
        f32 mSmaaReprojectionValue;  // 0x48
    };
    KSYS_CHECK_SIZE_NX150(DrawArg, 0x50);

    /// Passed to the callback that draws a pass the effect is set up to delegate. The callback
    /// replaces the passes the effect implements itself, so the game never binds one.
    struct CallbackArg {
        /// The effect the pass runs on.
        const FilterAA* mFilterAA;  // 0x00
        /// The context the pass runs with.
        DrawContext* mDrawContext;  // 0x08
        /// The state of the view the pass runs for.
        u32 mContextIndex;  // 0x10
        /// The render buffer of the draw arguments.
        const RenderBuffer* mRenderBuffer;  // 0x18
        /// The viewport of the draw arguments.
        const sead::Viewport* mViewport;  // 0x20
        /// The colour of the draw arguments.
        const TextureSampler* mColorSampler;  // 0x28
        /// The depth of the draw arguments.
        const TextureSampler* mDepthSampler;  // 0x30
        /// The normals of the draw arguments.
        const TextureSampler* mNormalSampler;  // 0x38
        /// Whether the depth is a normalized linear depth.
        bool mUseNormalizedLinearDepth;  // 0x40
    };
    KSYS_CHECK_SIZE_NX150(CallbackArg, 0x48);

    class Context {
    public:
        /// One history buffer of a context: the texture the previous frame was drawn into, the
        /// memory it is backed by and whether it has been prepared for the current frame.
        struct History {
            TextureSampler mTextureSampler;  // 0x000
            TextureData mTextureData;        // 0x170
            GPUMemBlock<u8> mMemBlock;       // 0x298
            bool mIsValid;                   // 0x2d0
            u8 _2d1[7];                      // 0x2d1
        };
        KSYS_CHECK_SIZE_NX150(History, 0x2d8);

        Context();
        ~Context();

        /// Returns the history buffer at the given index. An index past the last buffer falls back
        /// to the first one, like sead::Buffer does.
        History& getHistory_(s32 index) {
            return mHistory[static_cast<u32>(index) < 2 ? index : 0];
        }
        const History& getHistory_(s32 index) const {
            return mHistory[static_cast<u32>(index) < 2 ? index : 0];
        }

    private:
        /// Whether the anti-aliasing is applied to this context at all.
        alignas(8) bool mIsEnable;             // 0x000
        RenderBuffer mRenderBuffer;            // 0x008
        RenderTargetColor mRenderTargetColor;  // 0x070
        RenderTargetDepth mRenderTargetDepth;  // 0x1e8
        TextureSampler mTextureSampler0;       // 0x360
        TextureSampler mTextureSampler1;       // 0x4d0
        History mHistory[2];                   // 0x640
        /// The number of history buffers that are used.
        s32 mHistoryNum;  // 0xbf0
        /// The history buffer the next frame is written into.
        s32 mHistoryIndex;  // 0xbf4
        u8 _bf8[0x8];       // 0xbf8
        /// The projection and view matrices the reprojection of the previous frame transforms with.
        sead::Matrix44f mProjectionMatrix;       // 0xc00
        sead::Matrix34f mViewMatrix;             // 0xc40
        sead::Matrix44f mPrevProjectionMatrix;   // 0xc70
        sead::Matrix34f mPrevViewMatrix;         // 0xcb0
        sead::GraphicsContext mGraphicsContext;  // 0xce0

        /// Bit 0 selects the scale the SMAA colour edge pass offsets its subsamples with.
        u32 mFlags;  // 0xd54
        /// Cleared while the context is set up; no pass of the effect reads it.
        bool mIsReserved0;  // 0xd58
        /// Cleared while the context is set up; no pass of the effect reads it.
        sead::Vector2f mReserved1;  // 0xd5c
        /// The 1x1 dummy image the SMAA compute passes bind to the image slot they leave unused.
        TextureData mDummyTextureData;           // 0xd68
        GPUMemBlock<u8> mDummyTextureMemBlock;   // 0xe90
        UniformBlock mUniformBlock;              // 0xec8
        ShaderStorageBlock mShaderStorageBlock;  // 0xf40

        friend class FilterAA;
    };

    KSYS_CHECK_SIZE_NX150(Context, 0xfc0);

    FilterAA();
    ~FilterAA();

    void initialize(const InitializeArg& arg, sead::Heap* heap);

    /// Applies the anti-aliasing of the effect to the colour of the draw arguments and writes the
    /// result into their render buffer. The callback bound by mpCallback draws the pass while
    /// mAntialiasType is 3.
    void draw(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const;

    /// Fills the draw arguments from the parts of a single pass.
    void draw(DrawContext* draw_context, u32 context_index, const RenderBuffer& render_buffer,
              const sead::Viewport& viewport, const TextureSampler* color_sampler,
              const TextureSampler* depth_sampler, bool use_normalized_linear_depth,
              const TextureSampler* normal_sampler) const;

    /// Applies an FXAA pass to the colour of the draw arguments and writes the result into their
    /// render buffer.
    void FXAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const;

    /// Applies a reduced resolution anti-aliasing pass to the colour of the draw arguments.
    void ReduceAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const;

    /// Applies an SMAA pass to the colour of the draw arguments.
    void SMAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const;

private:
    /// Applies the pass mAntialiasType selects, unless the effect is disabled or the colour is not
    /// anti-aliased at all.
    void draw_(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const;

    /// Sets up the history buffer \a history_index of the view and returns it. The texture of the
    /// buffer is reallocated when its size differs from \a size.
    Context::History* prepareHistoryBuffer_(u32 context_index, u32 history_index,
                                            TextureFormat format, const sead::Vector2f& size) const;

    /// Renders the luminance of a colour sampler into the context's render buffer. The two vectors
    /// are the edge and span parameters of the luminance shader.
    void drawLuminanceMap_(DrawContext* draw_context, const TextureSampler* color_sampler,
                           const sead::Vector2f& size, u32 width, u32 fetch_quality,
                           bool use_full_kernel, const sead::Vector4f& edge_params,
                           const sead::Vector4f& span_params) const;

    // The shader programs of the passes, indexed by the values of the variation macros of their
    // program. The macro every dimension of a table is indexed by is given in front of it.

    /// The "fxaa_luma" program, by FETCH_TYPE 0 or 5.
    ShaderProgram* mFxaaLumaPrograms[2];  // 0x1d8
    /// The "fxaa" program, by FXAA_TYPE, ENABLE_ALPHA_OUT and FETCH_TYPE.
    ShaderProgram* mFxaaPrograms[2][2][7];  // 0x1e8
    /// The "fxaa_reprojection" program, by FXAA_TYPE, USE_NORMALIZED_LINEAR_DEPTH,
    /// ENABLE_ALPHA_OUT and FETCH_TYPE.
    ShaderProgram* mFxaaReprojectionPrograms[2][2][2][7];  // 0x2c8
    /// The "fxaa_debug" program, by FXAA_TYPE, FETCH_TYPE and DEBUG_NO 1 to 3.
    ShaderProgram* mFxaaDebugPrograms[2][7][3];  // 0x488
    /// The "smaa_line_detection" program, by IS_EDGE_DETECTION_DISCARDABLE and
    /// IS_EDGE_DETECTION_OUTPUT_DEPTH.
    ShaderProgram* mSmaaLineDetectionPrograms[2][2];  // 0x5d8
    /// The "smaa_weight_calculation" program, by IS_WEIGHT_CALCULATION_TINY_AREA and
    /// WEIGHT_CALCULATION_QUALITY.
    ShaderProgram* mSmaaWeightCalculationPrograms[2][4];  // 0x5f8
    /// The "smaa_compose" program.
    ShaderProgram* mSmaaComposeProgram;  // 0x638
    /// The "smaa_resolve" program, by IS_REPROJECTION.
    ShaderProgram* mSmaaResolvePrograms[2];  // 0x640
    /// The "smaac_line_detection" program, by IS_ENCODE_POS_STORAGE.
    ShaderProgram* mSmaaCLineDetectionPrograms[2];  // 0x650
    /// The "smaac_weight_calculation" program, by IS_WEIGHT_CALCULATION_TINY_AREA,
    /// WEIGHT_CALCULATION_QUALITY and IS_ENCODE_POS_STORAGE.
    ShaderProgram* mSmaaCWeightCalculationPrograms[2][4][2];  // 0x660
    /// The "smaac_utility" program, by STEP 2 or 4.
    ShaderProgram* mSmaaCUtilityPrograms[2];  // 0x6e0

    /// Allocates the SMAA area and search resource textures and sets up their samplers.
    void allocSMAAResourceTextures(sead::Heap* heap);

public:
    utl::ParameterObj mParameter;                    // 0x6f0
    utl::Parameter<s32> mAntialiasType;              // 0x720
    utl::Parameter<bool> mEnable;                    // 0x740
    utl::Parameter<s32> mFxaaDetectEdgeQuality;      // 0x760
    utl::Parameter<s32> mFxaaFetchTextureQuality;    // 0x780
    utl::Parameter<f32> mSubpixParam;                // 0x7a0
    utl::Parameter<f32> mMaxSpan;                    // 0x7c0
    utl::Parameter<f32> mSpanMultiply;               // 0x7e0
    utl::Parameter<f32> mSpanMinimum;                // 0x800
    utl::Parameter<bool> mFxaaReprojection;          // 0x820
    utl::Parameter<f32> mFxaaReprojectionMoveLimit;  // 0x840
    utl::Parameter<s32> mSmaaVariation;              // 0x860
    utl::Parameter<s32> mSmaaDetectEdgeQuality;      // 0x880
    utl::Parameter<s32> mSmaaLineDetectQuality;      // 0x8a0
    utl::Parameter<f32> mSmaaLineDetectThreshold;    // 0x8c0
    utl::Parameter<f32> mSmaaLineDetectLocalAdopt;   // 0x8e0
    utl::Parameter<s32> mSmaaWeightCalcQuality;      // 0x900
    utl::Parameter<f32> mSmaaVelocityPenaltyScale;   // 0x920
    utl::Parameter<u32> mDepthMaskFunc;              // 0x940
    utl::Parameter<f32> mDepthMaskReference;         // 0x960

private:
    /// The weights the fxaa_luma pass and uniform 3 of the fxaa programs read the colour with.
    sead::Vector4f mLuminanceWeight;  // 0x980

public:
    /// How much of the anti-aliased colour is applied; the GPU stress test drives it while it
    /// measures the frame time with different anti-aliasing settings. FXAA is only applied while
    /// it is positive, and while it is not 1.0 the pass writes an alpha of 1.0 - mAlphaRatio: 1.0
    /// keeps the source alpha.
    f32 mAlphaRatio;  // 0x990

private:
    u8 _994[0xa18 - 0x994];  // 0x994
    /// Draws the pass while mAntialiasType is 3; the game never binds one.
    sead::IDelegate1<CallbackArg const&>* mpCallback;  // 0xa18
    /// Zero to draw a normal FXAA pass; 1 to 3 select one of the fxaa_debug programs.
    s32 mDebugNo;  // 0xa20
    /// Zeroed by the constructor; no pass of the effect reads it.
    u32 mReserved;  // 0xa24
    /// The allocation type the dynamic textures of the passes are allocated with.
    u8 mAllocateType;  // 0xa28
    /// Whether the render buffers are bound with all of their colour targets attached.
    bool mBindAllTargets;  // 0xa29
    /// Whether the pass renders into a temporary target when the input size differs.
    bool mAllowTemporaryTarget;  // 0xa2a
    /// Whether the FXAA pass works on a luminance map instead of the raw colour.
    bool mUseLuminanceMap;  // 0xa2b
    // The SMAA configuration flags. Only the SMAA pass reads them, so their names follow what it
    // does with them.
    /// Whether SMAA sets up the compute storage block and allocates the line map, edge storage
    /// and weight map images of its compute passes.
    bool mSmaaUseComputeStorage;  // 0xa2c
    /// Whether the SMAA compute passes store their positions encoded, selecting the
    /// IS_ENCODE_POS_STORAGE variations.
    bool mSmaaEncodePosStorage;  // 0xa2d
    /// Whether SMAA dispatches its compute programs instead of drawing the fragment programs.
    bool mSmaaUseCompute;  // 0xa2e
    /// Whether the smaac_utility compute pass runs before the compute weight calculation.
    bool mSmaaUseComputeUtility;  // 0xa2f
    /// Whether SMAA runs the depth based edge detection, which renders into the depth target.
    bool mSmaaEnableDepthEdge;  // 0xa30
    /// Whether the SMAA edge detection is discardable, selecting the
    /// IS_EDGE_DETECTION_DISCARDABLE variation.
    bool mSmaaDiscardableEdge;  // 0xa31
    u8 _a32[0xa38 - 0xa32];     // 0xa32

public:
    /// The states of the views the effect is applied to. The draw passes update the render
    /// target and the graphics state of the context they run on, so the buffer is mutable.
    mutable sead::Buffer<Context> mContexts;  // 0xa38

private:
    /// The SMAA resource textures and their samplers.
    TextureData mSmaaSearchTextureData;          // 0xa48
    TextureData mSmaaAreaTextureData;            // 0xb70
    TextureSampler mSmaaSearchTextureSampler;    // 0xc98
    TextureSampler mSmaaAreaTextureSampler;      // 0xe08
    GPUMemBlock<u8> mSmaaSearchTextureMemBlock;  // 0xf78
    GPUMemBlock<u8> mSmaaAreaTextureMemBlock;    // 0xfb0

    /// The page the SMAA resource textures are registered with for the debug drawer.
    utl::DebugTexturePage mDebugTexturePage;  // 0xfe8
};
KSYS_CHECK_SIZE_NX150(FilterAA, 0x1228);
static_assert(offsetof(FilterAA, mParameter) == 0x6f0);
static_assert(offsetof(FilterAA, mAntialiasType) == 0x720);
static_assert(offsetof(FilterAA, mDepthMaskReference) == 0x960);
static_assert(offsetof(FilterAA, mAlphaRatio) == 0x990);
static_assert(offsetof(FilterAA, mContexts) == 0xa38);

}  // namespace pfx
}  // namespace agl
