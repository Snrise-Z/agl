#include "pfx/aglpfxHDRCompose.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "common/aglDrawContext.h"
#include "common/aglShaderLocation.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

namespace {

// The "hdr_compose" program, the pass that composes the HDR image into the final image.
constexpr s32 cHDRComposeProgramIndex = 0x40;

// The white texture the exposure is read from while the scene does not provide one.
constexpr s32 cWhiteTextureIndex = 7;

// The shader is compiled with a texcoord transform that is set up from a rotation in degrees.
constexpr f32 cDegToRad = 0.017453292f;

}  // namespace

HDRCompose::HDRCompose()
    : mVariation(0), mBloomVariation(0), mComposeParam(1.0f, 1.0f), mFlags(cFlagExposure) {
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
}

HDRCompose::~HDRCompose() {
    mContexts.freeBuffer();
}

void HDRCompose::initialize(s32 context_num, sead::Heap* heap) {
    mContexts.tryAllocBuffer(context_num, heap, 8);

    for (auto& context : mContexts) {
        context.mExposureTextureSampler = nullptr;
        context.mColorCorrectionTableSampler = nullptr;
        context.mColorCorrectionCoeff = sead::Vector2f::zero;
        context.mBloomSampler = nullptr;
        context.mExposure = 0.0f;
        context.mTexCoordScale = sead::Vector2f::ones;
        context.mTexCoordOffset = sead::Vector2f::zero;
        context.mTexCoordRotation = 0.0f;
    }

    mDebugTexturePage.setUp(context_num, "HDRCompose", heap);
}

void HDRCompose::calc() {}

void HDRCompose::calcGPU() const {}

void HDRCompose::calcGPU(s32 view_index) const {}

// NON_MATCHING: the same shaders, samplers and uniforms are selected, filled and bound in the same
// order and the same vertices are drawn; only register allocation and instruction scheduling
// differ: the two per-feature flags are held in different registers, the bloom flag is written
// after the bloom macro stride is read instead of before it, two of the rotation products are
// scheduled in the opposite order, and the index stream of the quad triangle is read in a
// different order before the draw call.
void HDRCompose::draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                      const sead::Viewport& viewport, const TextureData& texture_data) const {
    const Context& context = mContexts[view_index];
    context.mTextureSampler.applyTextureData(texture_data);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    render_buffer.bind(draw_context);
    viewport.apply(draw_context, render_buffer);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cHDRComposeProgramIndex);

    // Every step of the pass has its own variation macro, and a step without a texture selects the
    // variation without that step as well.
    const bool use_exposure_texture =
        context.mExposureTextureSampler != nullptr && (mFlags & cFlagExposureTexture) != 0;
    const bool use_color_correction =
        context.mColorCorrectionTableSampler != nullptr && (mFlags & cFlagColorCorrection) != 0;
    const bool use_bloom = context.mBloomSampler != nullptr && (mFlags & cFlagBloom) != 0;

    s32 variation_index = 0;
    if (use_bloom)
        variation_index += program->getVariationMacros()[0].mVariationNum * (mBloomVariation + 1);
    if (use_color_correction)
        variation_index += program->getVariationMacros()[1].mVariationNum;
    variation_index += program->getVariationMacros()[2].mVariationNum * mVariation;
    if ((mFlags & cFlagSecondAlternateVariation) != 0)
        variation_index += program->getVariationMacros()[3].mVariationNum * 2;
    else if ((mFlags & cFlagAlternateVariation) != 0)
        variation_index += program->getVariationMacros()[3].mVariationNum;

    program = program->getVariation(variation_index);

    const f32 exposure =
        (mFlags & cFlagExposure) != 0 ? exp2f(mContexts[view_index].mExposure) : 1.0f;

    program->activate(draw_context, true);
    const sead::Vector4f param(exposure, 1.0f, mComposeParam.x, mComposeParam.y);
    context.mTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1, false);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &param);

    // The shader rotates and scales the texture coordinates around the texcoord offset of the view.
    const f32 angle = context.mTexCoordRotation * cDegToRad;
    const f32 cos_angle = sead::Mathf::cos(angle);
    const f32 sin_angle = sead::Mathf::sin(angle);
    const f32 cos_scale_x = cos_angle * context.mTexCoordScale.x;
    const f32 sin_scale_x = sin_angle * context.mTexCoordScale.x;
    const f32 cos_scale_y = cos_angle * context.mTexCoordScale.y;
    const f32 sin_scale_y = sin_angle * context.mTexCoordScale.y;

    sead::Vector4f coeff[2];
    coeff[0].x = cos_scale_x;
    coeff[0].y = -sin_scale_y;
    coeff[0].z = sin_scale_x;
    coeff[0].w = cos_scale_y;

    const f32 pivot_x = context.mTexCoordOffset.x + 0.5f;
    const f32 pivot_y = context.mTexCoordOffset.y - 0.5f;
    coeff[1].x = sin_scale_x * pivot_y - cos_scale_x * pivot_x + 0.5f;
    coeff[1].y = sin_scale_y * pivot_x + cos_scale_y * pivot_y + 0.5f;
    coeff[1].z = 0.0f;
    coeff[1].w = 0.0f;

    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &coeff[0]);

    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &coeff[1]);

    if (use_exposure_texture) {
        context.mExposureTextureSampler->activate(draw_context, program->getSamplerLocation(0), -1,
                                                  false);
    } else {
        utl::PrimitiveTexture::instance()
            ->getTextureSampler(cWhiteTextureIndex)
            ->activate(draw_context, program->getSamplerLocation(0), -1, false);
    }

    if (use_color_correction) {
        uniform = program->getUniform(4);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &context.mColorCorrectionCoeff);

        context.mColorCorrectionTableSampler->activate(draw_context, program->getSamplerLocation(3),
                                                       -1, false);
    }

    if (use_bloom) {
        context.mBloomSampler->activate(draw_context, program->getSamplerLocation(2), -1, false);
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);

    const IndexStream& index_stream = utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
        utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        nvnCommandBufferDrawElements(
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
            index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
            index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

}  // namespace agl::pfx
