#include "pfx/aglpfxColorCorrection.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <mc/seadCoreInfo.h>

#include "Game/seadHostIOPropertyEvent.h"
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderLocation.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

namespace {

// The "color_correction" and "color_correction_map" programs of the shader archive.
constexpr s32 cColorCorrectionProgramIndex = 7;
constexpr s32 cColorCorrectionMapProgramIndex = 8;

// The number of entries one axis of the colour correction lookup table has.
constexpr s32 cLookupTableSize = 8;

// The number of curve points drawMap() uploads to each of the two curve uniforms.
constexpr u32 cCurvePointNum = 8;

// The value the hue is divided by before it is uploaded: the hue is a shift in degrees of a
// colour circle that repeats every 60 degrees.
constexpr f32 cHuePeriod = 60.0f;

// The id the host IO view sends in place of a property pointer when the effect's reset button is
// pressed.
constexpr uintptr_t cResetEventId = 0x186a1;

/// Evaluates the hostio curve \a curve at \a t. The specialization is called non-virtually so the
/// curve function table lookup is inlined.
inline f32 evaluateCurve(sead::hostio::Curve<f32>& curve, f32 t) {
    return curve.sead::hostio::Curve<f32>::interpolateToF32(t);
}

}  // namespace

ColorCorrection::~ColorCorrection() {
    destroy_();
}

void ColorCorrection::destroy_() {
    if (mTextureSamplers != nullptr) {
        delete[] mTextureSamplers;
        mTextureSamplers = nullptr;
        mTextureSamplerNum = 0;
    }

    mTextureDataMemAddr.deleteGPUMemBlock();

    if (mDebugTexturePage != nullptr) {
        mDebugTexturePage->cleanUp();
        delete mDebugTexturePage;
        mDebugTexturePage = nullptr;
    }
}

// NON_MATCHING: only the loop back-edge differs: the compiler tests the curve object's offset
// instead of the curve data's offset, which count down to zero on the same iteration.
void ColorCorrection::resetAll() {
    mHue = 0.0f;
    mSaturation = 1.0f;
    mBrightness = 1.0f;
    mGamma = 1.0f;

    mLUT.mCurve.reset();

    mOrderToycamHsb = false;

    for (s32 i = 0; i < 8; ++i) {
        const f32 value = static_cast<f32>(i) / 7.0f;
        mCurvePoint[i] = sead::Color4f(value, value, value, value);
    }
    mCurvePoint[8] = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);

    mToycamOffset1 = sead::Color4f::cBlack;
    mToycamOffset2 = sead::Color4f::cBlack;
    mToycamLevel1 = sead::Color4f::cWhite;
    mToycamLevel2 = sead::Color4f::cWhite;
    mToycamSaturation1 = 1.0f;
    mToycamSaturation2 = 1.0f;
    mToycamBrightness = 1.0f;
    mToycamContrast = 1.0f;
    mToycamMulColor = sead::Color4f::cWhite;

    mProgramSamplerNum = 0;
    mFlags = cFlagLutDirty;
}

void ColorCorrection::setBrightness(f32 brightness) {
    if (mBrightness.ref() == brightness)
        return;

    mBrightness = brightness;

    // The brightness curve only takes part in the colour correction while the value is not the
    // neutral one, which changes the program the effect is drawn with.
    const bool is_active = brightness != 1.0f;
    if (is_active != ((mFlags & cFlagBrightnessActive) != 0)) {
        mFlags = is_active ? (mFlags | cFlagBrightnessActive) : (mFlags & ~cFlagBrightnessActive);
        mFlags |= cFlagProgramDirty;
    }
    mFlags |= cFlagLutDirty;
}

void ColorCorrection::updateProgram_() const {
    const ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cColorCorrectionMapProgramIndex);

    // The map shader has one variation macro per colour correction step that can be turned off:
    // the hue, saturation and brightness group, the colour curves, the gamma and the two toy
    // camera passes. The number of samplers the selected variation reads is their sum.
    mProgramSamplerNum = 0;

    if ((mFlags & cFlagHueActive) != 0)
        mProgramSamplerNum = program->getVariationMacros()[0].mVariationNum * 2;
    else if ((mFlags & (cFlagSaturationActive | cFlagBrightnessActive)) != 0)
        mProgramSamplerNum = program->getVariationMacros()[0].mVariationNum;

    if ((mFlags & cFlagCurveActive) != 0)
        mProgramSamplerNum += program->getVariationMacros()[1].mVariationNum;

    if ((mFlags & cFlagGammaActive) != 0)
        mProgramSamplerNum += program->getVariationMacros()[2].mVariationNum;

    if ((mFlags & cFlagToycamActive) != 0)
        mProgramSamplerNum += program->getVariationMacros()[3].mVariationNum;

    if ((mFlags & cFlagToycamFirst) != 0)
        mProgramSamplerNum += program->getVariationMacros()[4].mVariationNum;

    mFlags &= ~cFlagProgramDirty;
}

// NON_MATCHING: the same shaders, uniforms, graphics context and draw call are set up in the
// same order with the same values; only codegen differs: register allocation and instruction
// scheduling, the two small frame temporaries (the current core id and the value the single
// float toy camera uniforms are uploaded from) get the opposite stack slots, the toy camera value
// is stored before instead of after the uniform location is looked up, and the index stream's
// format is read before instead of after the address of its index buffer is fetched.
void ColorCorrection::drawMap(DrawContext* draw_context) const {
    if (!mEnable.ref())
        return;

    // The map only has to be rebuilt when the lookup table is out of date.
    if ((mFlags & (cFlagLutDirty | cFlagMapRequested)) == 0)
        return;

    if (utl::DynamicTextureAllocator::instance()
            ->getContext(sead::CoreInfo::getCurrentCoreId())
            .isOverflowed())
        return;

    if ((mFlags & cFlagProgramDirty) != 0)
        updateProgram_();

    const ShaderProgram* program = detail::ShaderHolder::instance()
                                       ->getShaderProgram(cColorCorrectionMapProgramIndex)
                                       ->getVariation(mProgramSamplerNum);
    program->activate(draw_context, true);

    UniformLocation* uniform;
    {
        // The first component is the spacing of the eight curve points; the meaning of the other
        // three is not known, only the values the original uploads.
        const sead::Vector4f map_param(4.0f / 7.0f, 0.5002f, 0.5001f, 0.5001f);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &map_param);
    }
    {
        // The hue is uploaded as a fraction of 60 degrees, and the gamma as its inverse.
        const sead::Vector4f correction_param(mHue.ref() / cHuePeriod, mSaturation.ref(),
                                              mBrightness.ref(), 1.0f / mGamma.ref());
        uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &correction_param);
    }

    // The eight points the curves are sampled at, and the same points shifted by one so that the
    // shader can interpolate between two neighbouring points.
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, cCurvePointNum * 4, &mCurvePoint[0]);

    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, cCurvePointNum * 4, &mCurvePoint[1]);

    if ((mFlags & cFlagToycamActive) != 0) {
        const sead::Color4f level1 = mToycamLevel1.ref() * mToycamLevel1.ref().a;
        const sead::Color4f level2 = mToycamLevel2.ref() * mToycamLevel2.ref().a;

        // The shader divides the image by the level, so the level is uploaded inverted.
        const sead::Vector4f level1_inv(1.0f / level1.r, 1.0f / level1.g, 1.0f / level1.b, 1.0f);
        const sead::Vector4f level2_inv(1.0f / level2.r, 1.0f / level2.g, 1.0f / level2.b, 1.0f);

        const sead::Color4f mul_color = mToycamMulColor.ref() * mToycamMulColor.ref().a;

        uniform = program->getUniform(4);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &mToycamOffset1.ref());

        uniform = program->getUniform(5);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &mToycamOffset2.ref());

        uniform = program->getUniform(6);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &level1_inv);

        uniform = program->getUniform(7);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &level2_inv);

        // The toy camera filter has four single float uniforms: the saturation of each of its
        // passes, the brightness and the contrast. Each one is uploaded from a temporary that
        // only lives for that upload.
        {
            const f32 saturation1 = mToycamSaturation1.ref();
            uniform = program->getUniform(8);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &saturation1);
        }
        {
            const f32 saturation2 = mToycamSaturation2.ref();
            uniform = program->getUniform(9);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &saturation2);
        }
        {
            // The brightness is centred around half, so 0.5 is the neutral value.
            const f32 brightness = 0.5f - (1.0f - mToycamBrightness.ref()) * 0.5f;
            uniform = program->getUniform(10);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &brightness);
        }
        {
            const f32 contrast = mToycamContrast.ref();
            uniform = program->getUniform(11);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &contrast);
        }

        uniform = program->getUniform(12);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &mul_color);
    }

    sead::GraphicsContext graphics_context;
    graphics_context.setBlendEnableMask(0);
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.apply(draw_context);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);
    mRenderBuffer.bind(draw_context);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const IndexStream& index_stream =
        utl::PrimitiveShape::instance()->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        nvnCommandBufferDrawElements(
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
            index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
            index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
    }

    mRenderTargetColor[0].invalidateGPUCache(draw_context);

    mFlags &= ~cFlagLutDirty;
}

void ColorCorrection::draw(DrawContext* draw_context, s32 color_target_index,
                           const RenderBuffer& render_buffer) const {
    if (!mEnable.ref())
        return;

    const TextureData& src = *render_buffer.getRenderTargetColor(0);
    getSampler_(color_target_index)->applyTextureData(src);

    draw(draw_context, color_target_index, render_buffer, *getSampler_(color_target_index));
}

void ColorCorrection::draw(DrawContext* draw_context, s32 color_target_index,
                           const RenderBuffer& render_buffer, const TextureData& src) const {
    if (!mEnable.ref())
        return;

    getSampler_(color_target_index)->applyTextureData(src);

    draw(draw_context, color_target_index, render_buffer, *getSampler_(color_target_index));
}

// NON_MATCHING: the same shaders, samplers, uniforms and geometry are set up in the same order
// and the same vertices are drawn; only register allocation and instruction scheduling differ:
// the index stream's format is read before instead of after the address of its index buffer is
// fetched, and the primitive shape of that stream is reloaded for it.
void ColorCorrection::draw(DrawContext* draw_context, s32 color_target_index,
                           const RenderBuffer& render_buffer, const TextureSampler& src) const {
    if (!mEnable.ref())
        return;

    mGraphicsContext.apply(draw_context);

    sead::Viewport viewport(render_buffer);
    viewport.apply(draw_context, render_buffer);
    render_buffer.bind(draw_context);

    const ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cColorCorrectionProgramIndex);
    program->activate(draw_context, true);

    // The lookup table is sampled with the scale and the offset that map the [0, 1] color range
    // onto the table texels.
    const sead::Vector4f lookup_param(mLookupTableScale, mLookupTableOffset, 0.0f, 0.0f);
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &lookup_param);

    src.activate(draw_context, program->getSamplerLocation(0), -1, false);
    mTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const IndexStream& index_stream =
        utl::PrimitiveShape::instance()->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        nvnCommandBufferDrawElements(
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
            index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
            index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

void ColorCorrection::genMessageParameters(sead::hostio::Context* context) {
    if ((mFlags & cFlagToycamFirst) != 0) {
        genMessageToyCameraParameters(context);

        mHue.genMessageParameter(context, mHue.getMeta());
        mSaturation.genMessageParameter(context, mSaturation.getMeta());
        mBrightness.genMessageParameter(context, mBrightness.getMeta());
    } else {
        mHue.genMessageParameter(context, mHue.getMeta());
        mSaturation.genMessageParameter(context, mSaturation.getMeta());
        mBrightness.genMessageParameter(context, mBrightness.getMeta());

        genMessageToyCameraParameters(context);
    }

    mLUT.genMessageParameters(context);

    mGamma.genMessageParameter(context, mGamma.getMeta());
}

void ColorCorrection::genMessageToyCameraParameters(sead::hostio::Context* context) {
    mToycamEnable.genMessageParameter(context, mToycamEnable.getMeta());

    // The toy camera parameters of a disabled filter are hidden.
    if ((mFlags & cFlagToycamActive) == 0)
        return;

    mToycamOffset1.genMessageParameter(context, mToycamOffset1.getMeta());
    mToycamLevel1.genMessageParameter(context, mToycamLevel1.getMeta());
    mToycamSaturation1.genMessageParameter(context, mToycamSaturation1.getMeta());
    mToycamOffset2.genMessageParameter(context, mToycamOffset2.getMeta());
    mToycamLevel2.genMessageParameter(context, mToycamLevel2.getMeta());
    mToycamSaturation2.genMessageParameter(context, mToycamSaturation2.getMeta());
    mToycamBrightness.genMessageParameter(context, mToycamBrightness.getMeta());
    mToycamContrast.genMessageParameter(context, mToycamContrast.getMeta());
    mToycamMulColor.genMessageParameter(context, mToycamMulColor.getMeta());
}

void ColorCorrection::listenPropertyEvent(const sead::hostio::PropertyEvent* event) {
    utl::IParameterIO::listenPropertyEventIO(this, event);

    if (event->mProperty == reinterpret_cast<void*>(cResetEventId))
        resetAll();

    // The parameters of the lookup table are the members of the effect between the table and the
    // debug texture page; host IO reports the property that was edited as a pointer.
    const u8* property = static_cast<const u8*>(event->mProperty);
    if (reinterpret_cast<const u8*>(&mLUT) <= property &&
        property < reinterpret_cast<const u8*>(&mDebugTexturePage)) {
        mLUT.listenPropertyEventParameters(this, event);
        updateCurves_();
    }

    // The flags that select the program variation and the parts of the map the parameters turn on
    // are recomputed from the parameters.
    mFlags = mHue.ref() != 0.0f ? (mFlags | cFlagHueActive) : (mFlags & ~cFlagHueActive);
    mFlags = mSaturation.ref() != 1.0f ? (mFlags | cFlagSaturationActive) :
                                         (mFlags & ~cFlagSaturationActive);
    mFlags = mBrightness.ref() != 1.0f ? (mFlags | cFlagBrightnessActive) :
                                         (mFlags & ~cFlagBrightnessActive);
    mFlags = mGamma.ref() != 1.0f ? (mFlags | cFlagGammaActive) : (mFlags & ~cFlagGammaActive);
    mFlags = mToycamEnable.ref() ? (mFlags | cFlagToycamActive) : (mFlags & ~cFlagToycamActive);
    mFlags = mOrderToycamHsb.ref() ? (mFlags | cFlagToycamFirst) : (mFlags & ~cFlagToycamFirst);
    mFlags |= cFlagLutDirty | cFlagProgramDirty;
}

void ColorCorrection::updateCurves_() {
    bool is_curve_active = false;

    for (s32 i = 0; i < cLookupTableSize; ++i) {
        const f32 t = static_cast<f32>(i) / 7.0f;

        sead::Color4f& point = mCurvePoint[i];
        point.r = evaluateCurve(mLUT.mCurve.getCurve(0), t);
        point.g = evaluateCurve(mLUT.mCurve.getCurve(1), t);
        point.b = evaluateCurve(mLUT.mCurve.getCurve(2), t);
        point.a = evaluateCurve(mLUT.mCurve.getCurve(3), t);

        // A curve that does not follow the linear ramp the curve points are sampled at needs the
        // shader to evaluate it.
        if (!sead::Mathf::equalsEpsilon(t, point.r) || !sead::Mathf::equalsEpsilon(t, point.g) ||
            !sead::Mathf::equalsEpsilon(t, point.b)) {
            is_curve_active = true;
        }
    }

    // The curve is clamped to its last point.
    mCurvePoint[cLookupTableSize].r = mCurvePoint[cLookupTableSize - 1].r;
    mCurvePoint[cLookupTableSize].g = mCurvePoint[cLookupTableSize - 1].g;
    mCurvePoint[cLookupTableSize].b = mCurvePoint[cLookupTableSize - 1].b;
    mCurvePoint[cLookupTableSize].a = mCurvePoint[cLookupTableSize - 1].a;

    if (is_curve_active != ((mFlags & cFlagCurveActive) != 0)) {
        mFlags = is_curve_active ? (mFlags | cFlagCurveActive) : (mFlags & ~cFlagCurveActive);
        mFlags |= cFlagProgramDirty;
    }
    mFlags |= cFlagLutDirty;
}

void ColorCorrection::postRead_() {
    mFlags |= cFlagPostRead;

    updateCurves_();

    // The flags that select the program variation and the parts of the map the parameters turn on
    // are recomputed from the parameters.
    mFlags = mHue.ref() != 0.0f ? (mFlags | cFlagHueActive) : (mFlags & ~cFlagHueActive);
    mFlags = mSaturation.ref() != 1.0f ? (mFlags | cFlagSaturationActive) :
                                         (mFlags & ~cFlagSaturationActive);
    mFlags = mBrightness.ref() != 1.0f ? (mFlags | cFlagBrightnessActive) :
                                         (mFlags & ~cFlagBrightnessActive);
    mFlags = mGamma.ref() != 1.0f ? (mFlags | cFlagGammaActive) : (mFlags & ~cFlagGammaActive);
    mFlags = mToycamEnable.ref() ? (mFlags | cFlagToycamActive) : (mFlags & ~cFlagToycamActive);
    mFlags = mOrderToycamHsb.ref() ? (mFlags | cFlagToycamFirst) : (mFlags & ~cFlagToycamFirst);
    mFlags |= cFlagLutDirty | cFlagProgramDirty;
}

}  // namespace agl::pfx
