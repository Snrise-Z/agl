#pragma once

#include <gfx/seadGraphicsContext.h>
#include <hostio/seadHostIONode.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "proc/aglLUT.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}  // namespace sead

namespace agl::utl {
class DebugTexturePage;
}  // namespace agl::utl

namespace agl::pfx {

/// The colour correction post effect. It grades the rendered image with a brightness/contrast/gamma
/// colour curve and an optional toy camera filter, and keeps all of its settings in its parameter
/// IO so that they can be edited in the host IO view or saved to a parameter archive.
class ColorCorrection : public sead::hostio::Node, public utl::IParameterIO {
public:
    /// The bits of mFlags.
    enum Flag : u32 {
        /// The lookup table texture is out of date; drawMap() rebuilds it.
        cFlagLutDirty = 1 << 0,
        /// The program variation the active parameters select is out of date; updateProgram_()
        /// recomputes it.
        cFlagProgramDirty = 1 << 1,
        /// mHue is not the neutral value.
        cFlagHueActive = 1 << 2,
        /// mSaturation is not the neutral value.
        cFlagSaturationActive = 1 << 3,
        /// mBrightness is not the neutral value.
        cFlagBrightnessActive = 1 << 4,
        /// mGamma is not the neutral value.
        cFlagGammaActive = 1 << 5,
        /// The colour curves are not the identity curves, so the map has to evaluate them.
        cFlagCurveActive = 1 << 6,
        /// The toy camera filter is enabled.
        cFlagToycamActive = 1 << 7,
        /// The toy camera filter is applied before the colour correction.
        cFlagToycamFirst = 1 << 8,
        /// Nothing sets this flag in this version of the effect; drawMap() draws the map while it
        /// is set, as it does while cFlagLutDirty is set.
        cFlagMapRequested = 1 << 16,
        /// Set by postRead_(); nothing reads it in this version of the effect.
        cFlagPostRead = 1 << 17,
    };

    ColorCorrection();
    ~ColorCorrection() override;

    /// Sets the effect up: gives the parameters their default values and acquires the render
    /// targets and the lookup table texture from the heap.
    void initialize(s32, sead::Heap* heap, bool);

    /// Restores every parameter the effect exposes to its default value.
    void resetAll();

    void postRead_() override;

    /// Draws the colour correction map, which shows the colour correction the parameters of the
    /// effect result in.
    void drawMap(agl::DrawContext* draw_context) const;
    /// Draws the colour correction of the render target of \a render_buffer into
    /// \a render_buffer.
    void draw(agl::DrawContext* draw_context, s32 color_target_index,
              const agl::RenderBuffer& render_buffer) const;
    /// Draws the colour correction of \a src into \a render_buffer.
    void draw(agl::DrawContext* draw_context, s32 color_target_index,
              const agl::RenderBuffer& render_buffer, const agl::TextureData& src) const;
    void draw(agl::DrawContext* draw_context, s32 color_target_index,
              const agl::RenderBuffer& render_buffer, const agl::TextureSampler& src) const;

    /// Sets the brightness multiplier of the colour correction.
    void setBrightness(f32 brightness);

    /// Exposes the parameters of the effect to the host IO view.
    void genMessageParameters(sead::hostio::Context* context);
    /// Applies a property that was edited in the host IO view to the effect.
    void listenPropertyEvent(const sead::hostio::PropertyEvent* event);

private:
    /// Releases the GPU resources the effect owns.
    void destroy_();
    /// Picks the variation of the map shader from the parameters that are active.
    void updateProgram_() const;
    /// Samples the colour curves the parameters describe.
    void updateCurves_();
    /// Exposes the toy camera parameters of the effect to the host IO view.
    void genMessageToyCameraParameters(sead::hostio::Context* context);

    /// The sampler the draw calls take the source texture of \a color_target_index from; the
    /// first sampler is used while the effect has fewer samplers than the index.
    TextureSampler* getSampler_(s32 color_target_index) const {
        if (static_cast<u32>(color_target_index) < static_cast<u32>(mTextureSamplerNum))
            return &mTextureSamplers[color_target_index];
        return mTextureSamplers;
    }

public:
    /// The parameters of the effect, exposed as a single parameter object.
    utl::ParameterObj mParamObj;  // 0x1d8

    /// Whether the effect is applied at all.
    utl::Parameter<bool> mEnable;  // 0x208
    /// The hue shift, in degrees.
    utl::Parameter<f32> mHue;  // 0x228
    /// The saturation multiplier.
    utl::Parameter<f32> mSaturation;  // 0x248
    /// The brightness multiplier.
    utl::Parameter<f32> mBrightness;  // 0x268
    /// The gamma value the colour curve is applied with.
    utl::Parameter<f32> mGamma;  // 0x288
    /// Whether the toy camera filter is applied before instead of after the colour correction.
    utl::Parameter<bool> mOrderToycamHsb;  // 0x2a8
    /// Whether the toy camera filter is applied.
    utl::Parameter<bool> mToycamEnable;  // 0x2c8

    /// The tone offset of the first toy camera pass.
    utl::Parameter<sead::Color4f> mToycamOffset1;  // 0x2e8
    /// The tone offset of the second toy camera pass.
    utl::Parameter<sead::Color4f> mToycamOffset2;  // 0x310
    /// The level correction of the first toy camera pass.
    utl::Parameter<sead::Color4f> mToycamLevel1;  // 0x338
    /// The level correction of the second toy camera pass.
    utl::Parameter<sead::Color4f> mToycamLevel2;  // 0x360
    /// The saturation multiplier of the first toy camera pass.
    utl::Parameter<f32> mToycamSaturation1;  // 0x388
    /// The saturation multiplier of the second toy camera pass.
    utl::Parameter<f32> mToycamSaturation2;  // 0x3a8
    /// The brightness multiplier of the toy camera filter.
    utl::Parameter<f32> mToycamBrightness;  // 0x3c8
    /// The contrast of the toy camera filter.
    utl::Parameter<f32> mToycamContrast;  // 0x3e8
    /// The colour the toy camera filter multiplies the image with.
    utl::Parameter<sead::Color4f> mToycamMulColor;  // 0x408

    /// The graphics state the effect is drawn with.
    sead::GraphicsContext mGraphicsContext;  // 0x430

    /// The scale and the offset the lookup table texture is sampled with: (size - 1) / size and
    /// 1 / (2 * size) for a table of size entries per axis. initialize() sets them.
    f32 mLookupTableScale;   // 0x4a4
    f32 mLookupTableOffset;  // 0x4a8

    /// The frame buffer the effect's own render targets are bound through.
    RenderBuffer mRenderBuffer;  // 0x4b0

    /// The intermediate images the effect draws its passes into.
    RenderTargetColor mRenderTargetColor[8];  // 0x518

    /// The 3D lookup table texture the colour correction looks colours up in.
    TextureData mTextureData;  // 0x10d8

    /// The sampler the colour correction reads the lookup table texture with.
    TextureSampler mTextureSampler;  // 0x1200

    /// The GPU memory the lookup table texture image is stored in.
    GPUMemAddrBase mTextureDataMemAddr;  // 0x1370
    /// The number of samplers in mTextureSamplers.
    s32 mTextureSamplerNum;  // 0x1388
    /// The samplers the draw calls pick the source textures from.
    TextureSampler* mTextureSamplers;  // 0x1390
    /// The number of texture samplers the active shaders use; selects the program variant.
    mutable s32 mProgramSamplerNum;  // 0x1398

    /// The colour curve sampled at the eight evenly spaced points mCurvePoint[0..7] plus a copy of
    /// the last point, which the curve is clamped to.
    sead::Color4f mCurvePoint[9];  // 0x139c

    /// The colour curves the effect is driven by.
    proc::LUT mLUT;  // 0x1430

    /// The debug texture page the intermediate images are shown on.
    utl::DebugTexturePage* mDebugTexturePage;  // 0x16b0

    /// The dirty and active flags of the effect; see Flag. drawMap() and updateProgram_() clear
    /// the flags they act on, so the flags stay mutable.
    mutable u32 mFlags;  // 0x16b8
};

KSYS_CHECK_SIZE_NX150(ColorCorrection, 0x16c0);

static_assert(offsetof(ColorCorrection, mGraphicsContext) == 0x430);
static_assert(offsetof(ColorCorrection, mLookupTableScale) == 0x4a4);
static_assert(offsetof(ColorCorrection, mRenderBuffer) == 0x4b0);

}  // namespace agl::pfx
