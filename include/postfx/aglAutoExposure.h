#pragma once

#include <basis/seadTypes.h>
#include <hostio/seadHostIONode.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureEnum.h"
#include "postfx/aglAutoExposureVtxStream.h"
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

/// The auto exposure post effect. It builds a luminance histogram of the scene, derives the
/// exposure from it and hands the result to the next pass.
class AutoExposure : public sead::hostio::Node, public utl::IParameterIO {
public:
    /// A render target the auto exposure passes write to, together with the sampler that reads it
    /// back.
    class ResultBuffer {
    public:
        void Create(sead::Heap* heap, s32 width, s32 height, TextureFormat format);
        void Bind(DrawContext* draw_context);

    private:
        friend class AutoExposure;

        s32 mWidth;                            // 0x000
        s32 mHeight;                           // 0x004
        TextureSampler mTextureSampler;        // 0x008
        RenderTargetColor mRenderTargetColor;  // 0x178
        RenderBuffer mRenderBuffer;            // 0x2f0
        TextureData mTextureData;              // 0x358
        GPUMemAddrBase mImageAddr;             // 0x480
    };
    KSYS_CHECK_SIZE_NX150(ResultBuffer, 0x498);

    /// One view's worth of auto exposure result buffers.
    class Context {
    public:
        Context();
        ~Context();

    private:
        friend class AutoExposure;

        TextureSampler mTextureSampler0;  // 0x000
        TextureSampler mTextureSampler1;  // 0x170
        ResultBuffer mResultBuffers[4];   // 0x2e0
        /// The results that are read and written this frame; calc() ping-pongs them.
        s32 mReadIndex;   // 0x1540
        s32 mWriteIndex;  // 0x1544
        /// Set by draw() and cleared by calc() when the indices are swapped.
        bool mNeedsSwap;  // 0x1548
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x1550);

    AutoExposure();
    ~AutoExposure() override;

    /// Allocates the per-view contexts and the histogram debug geometry and registers the debug
    /// texture page.
    void initialize(s32 context_num, sead::Heap* heap);

    /// Swaps the input and output result buffers of every view.
    void calc();
    /// Empty in the original; the exposure is computed while the pass is drawn.
    void calcGPU() const;

    /// Uploads the parameters every auto exposure shader reads.
    void setCommonShaderParam(DrawContext* draw_context, const ShaderProgram* program) const;

    /// Draws the histogram accumulation, the histogram calculation and the simple exposure pass of
    /// the given view.
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              const TextureData* texture_data) const;

    /// Accumulates the luminance histogram into the histogram buffer of the view.
    void drawHistogram(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                       const TextureData* texture_data) const;

    /// Derives the exposure from the luminance histogram of the view.
    void drawHistogramCalc(DrawContext* draw_context, s32 view_index,
                           const RenderBuffer& render_buffer,
                           const TextureData* texture_data) const;

    /// Derives the exposure from the average luminance of the view.
    void drawSimple(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                    const TextureData* texture_data) const;

    /// Draws the histogram debug geometry and the debug view of the result.
    void drawDebug(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                   const TextureData* texture_data) const;

    /// Draws the histogram values as a spiral of points.
    void drawHistogramDebugVertex(DrawContext* draw_context, s32 view_index,
                                  const RenderBuffer& render_buffer,
                                  const TextureData* texture_data) const;
    /// Draws the histogram result into the debug texture page.
    void drawHistogramDebug(DrawContext* draw_context, s32 view_index) const;

    /// The flags that select which of the passes draw() runs.
    enum Flag : u32 {
        /// Draw the histogram debug vertex (spiral of points) pass.
        cFlagHistogramDebugVertex = 1 << 1,
        /// Draw the simple exposure pass instead of the histogram passes.
        cFlagSimple = 1 << 2,
        /// The histogram buffers were bound and cleared this frame.
        cFlagHistogramBound = 1 << 3,
        /// The histogram buffers are dirty and are bound and cleared again.
        cFlagHistogramReset = 1 << 4,
    };

private:
    /// The context of the given view, or the first context when the view does not have one.
    Context& getContext_(s32 view_index) const {
        Context* context = &mContexts[view_index];
        if (static_cast<u32>(view_index) >= static_cast<u32>(mContextNum))
            context = mContexts;
        return *context;
    }

    s32 mContextNum;     // 0x1d8
    Context* mContexts;  // 0x1e0
    /// The pass selection flags; see Flag.
    mutable u32 mFlags;                       // 0x1e8
    utl::DebugTexturePage mDebugTexturePage;  // 0x1f0
    AutoExposureVtxStream mVtxStream;         // 0x430
    utl::ParameterObj mParamObj;              // 0x808
    utl::Parameter<bool> mIsEnable;           // 0x838
    /// The speed the exposure rises with, per frame.
    utl::Parameter<f32> mBlendRateUp;  // 0x858
    /// The speed the exposure falls with, per frame.
    utl::Parameter<f32> mBlendRateDown;  // 0x878
    /// The exposure the histogram is centred on.
    utl::Parameter<f32> mExposureMid;  // 0x898
    /// The lower bound of the exposure multiplier.
    utl::Parameter<f32> mRangeMin;  // 0x8b8
    /// The upper bound of the exposure multiplier.
    utl::Parameter<f32> mRangeMax;  // 0x8d8
    /// The x offset of the sample point of the histogram debug view.
    utl::Parameter<f32> mVertexOffsetX;  // 0x8f8
    /// The y offset of the sample point of the histogram debug view.
    utl::Parameter<f32> mVertexOffsetY;  // 0x918
    /// The x scale of the sample point of the histogram debug view.
    utl::Parameter<f32> mVertexScaleX;  // 0x938
    /// The y scale of the sample point of the histogram debug view.
    utl::Parameter<f32> mVertexScaleY;  // 0x958

    // The four shader constants the constructor writes once; what each of them selects is not
    // established yet.
    f32 mExposureRateScale;  // 0x978
    f32 mRangeScale;         // 0x97c
    f32 mRangeMaxValue;      // 0x980
    f32 mRangeMinValue;      // 0x984
};
KSYS_CHECK_SIZE_NX150(AutoExposure, 0x988);

}  // namespace pfx
}  // namespace agl
