#include "pfx/aglpfxSky.h"
#include "pfx/aglpfxSkyDrawState.h"
#include "pfx/aglpfxSkyLutSize.h"
#include "pfx/aglpfxSkyPrecomputeState.h"
#include "pfx/aglpfxSkyScatteringParam.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

/// Allocates the GPU memory block of a texture of the given size and points the sampler at it. The
/// textures of the sky are stored at full float precision: the lookups hold values whose range no
/// normalized format covers.
// NON_MATCHING: the temporary address flushed afterwards and the temporary passed to setImagePtr
// get two stack slots instead of one shared slot, which moves the TextureData local and the saved
// registers; the calls, their order and the arguments are identical.
void initSkyTextureSampler(TextureSampler* sampler, sead::Heap* heap, u32 width, u32 height) {
    TextureData texture_data;
    texture_data.initialize_(
        TextureType::cTextureType_2D, TextureFormat::cTextureFormat_R16_G16_B16_A16_float, width,
        height, 1, 1, static_cast<TextureAttribute>(0), static_cast<MultiSampleType>(0), true);

    const u32 storage_size = texture_data.getStorageSize();
    const s32 alignment = static_cast<s32>(texture_data.getAlignment());
    GPUMemBlock<u8>* mem_block = new (heap, 8) GPUMemBlock<u8>;
    mem_block->allocBuffer_(storage_size, heap, alignment, MemoryAttribute::CpuCached);

    GPUMemAddr<u8> mem_addr(*mem_block, 0);
    texture_data.setImagePtr(mem_addr.getVoidAddr(), 0);
    // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
    const GPUMemAddrBase image_addr(texture_data.getImageAddr());
    image_addr.flushCPUCache(texture_data.getStorageSize());

    sampler->applyTextureData(texture_data);
}

/// Activates one of the bake programs and uploads the sizes of the tables it fills and the angles
/// their axes span.
void activateSkyBakeProgram(SkyDrawState* state, ShaderProgram* program, const SkyLutSize* size) {
    state->mProgram = program;
    program->activate(state->mDrawContext, true);

    UniformLocation* uniform = state->mProgram->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeBakedInscatter);
    uniform = state->mProgram->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeBakedRangeTransmittance);
    uniform = state->mProgram->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeIrradiance);
    uniform = state->mProgram->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeAltitude);
    uniform = state->mProgram->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeSunZenithAngle);
    uniform = state->mProgram->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeViewZenithAngle);
    uniform = state->mProgram->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeSunViewAngle);
}

/// Draws the layer the sky is drawn at from the altitude the shader's non-linear altitude curve is
/// evaluated with. The program is the one activateSkyBakeProgram activated last.
// NON_MATCHING: instruction scheduling and register allocation only; the state pointers are loaded
// later and the float compare selects with the inverted condition, but the same values are
// uploaded to the same uniforms in the same order.
void drawSkyAltitudeLayer(SkyDrawState* state, bool below_horizon, f32 altitude) {
    // The curve has to stay monotonic at and beyond the ends of the altitude range.
    f32 offset = 0.0f;
    if (altitude >= 1.0f)
        offset = -0.001f;
    if (altitude <= 0.0f)
        offset = 0.001f;

    const f32 earth_radius = 6360.0f;
    const f32 altitude_on_sphere =
        offset + sead::Mathf::sqrt(altitude * altitude * 766800.0f + 40449600.0f);
    const f32 offset_on_sphere =
        sead::Mathf::sqrt(altitude_on_sphere * altitude_on_sphere - 40449600.0f);

    UniformLocation* uniform = state->mProgram->getUniform(15);
    if (uniform->isValid()) {
        const sead::Vector4f non_linear_param(6420.0f - altitude_on_sphere,
                                              offset_on_sphere + 875.67114f,
                                              altitude_on_sphere - earth_radius, offset_on_sphere);
        uniform->setUniformNVN(state->mDrawContext, 4, &non_linear_param);
    }
    uniform = state->mProgram->getUniform(17);
    if (uniform->isValid()) {
        const f32 altitude_param = altitude;
        uniform->setUniformNVN(state->mDrawContext, 1, &altitude_param);
    }
    uniform = state->mProgram->getUniform(18);
    if (uniform->isValid()) {
        const s32 effective_below_horizon = below_horizon;
        uniform->setUniformNVN(state->mDrawContext, 1, &effective_below_horizon);
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(
        state->mDrawContext);
    const IndexStream& index_stream = utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
        utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        nvnCommandBufferDrawElements(
            state->mDrawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer,
            index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
            index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

/// Activates one of the precompute programs and uploads the sizes of the tables it fills, the
/// angles their axes span and the scattering parameters of the sky.
// NON_MATCHING: instruction scheduling only; the scalar sky parameters are loaded inside the
// uniform validity check instead of before it and the state pointers are reloaded separately, but
// the same uniforms are set in the same order with the same values.
void activateSkyPrecomputeProgram(SkyPrecomputeState* state, ShaderProgram* program,
                                  const SkyLutSize* size) {
    state->mProgram = program;
    program->activate(state->mDrawContext, true);

    UniformLocation* uniform = state->mProgram->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeTransmittance);
    uniform = state->mProgram->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeIrradiance);
    uniform = state->mProgram->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeAltitude);
    uniform = state->mProgram->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeSunZenithAngle);
    uniform = state->mProgram->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeViewZenithAngle);
    uniform = state->mProgram->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 4, &size->mSizeSunViewAngle);
    uniform = state->mProgram->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(state->mDrawContext, 3,
                               &state->mSky->mParam.mScatteringCoeffRayleigh);
    uniform = state->mProgram->getUniform(7);
    if (uniform->isValid()) {
        const f32 value = state->mSky->mParam.mStaticMieScatteringCoeff.ref();
        uniform->setUniformNVN(state->mDrawContext, 1, &value);
    }
    uniform = state->mProgram->getUniform(8);
    if (uniform->isValid()) {
        const f32 value = state->mSky->mParam.mStaticMieSymmetricalProp.ref();
        uniform->setUniformNVN(state->mDrawContext, 1, &value);
    }
    uniform = state->mProgram->getUniform(9);
    if (uniform->isValid()) {
        const f32 value = state->mSky->mParam.mStaticRayleighBaseHeight.ref();
        uniform->setUniformNVN(state->mDrawContext, 1, &value);
    }
    uniform = state->mProgram->getUniform(10);
    if (uniform->isValid()) {
        const f32 value = state->mSky->mParam.mStaticMieBaseHeight.ref();
        uniform->setUniformNVN(state->mDrawContext, 1, &value);
    }
}

/// Draws the sky of one view: binds the lookup tables and the baked tables of the view, uploads
/// the scattering, fog and sun parameters of the sky and draws the sky quad.
// NON_MATCHING: register allocation and instruction scheduling only; the sky and the context of
// the view stay in registers instead of being re-read for every access, but the same samplers,
// uniforms and draw call are issued in the same order.
void drawSkyScatteringPass(const SkyScatteringParam* param, DrawContext* draw_context,
                           ShaderProgram* program, const SkyLutSize* size) {
    Sky* sky = param->mSky;
    Sky::Context& context = sky->mContexts[param->mViewIndex];

    sky->mTransmittanceTextureSampler.activate(draw_context, program->getSamplerLocation(2), -1,
                                               false);
    sky->mIrradianceTextureSampler.activate(draw_context, program->getSamplerLocation(3), -1,
                                            false);
    sky->mInscatterTextureSampler.activate(draw_context, program->getSamplerLocation(4), -1, false);
    context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(5), -1, false);
    context.mTextureSampler1.activate(draw_context, program->getSamplerLocation(6), -1, false);
    context.mTextureSampler2.activate(draw_context, program->getSamplerLocation(7), -1, false);
    if (param->mColorTexture != nullptr) {
        context.mTextureSampler3.applyTextureData(*param->mColorTexture);
        context.mTextureSampler3.activate(draw_context, program->getSamplerLocation(0), -1, false);
    }
    if (param->mDepthTexture != nullptr) {
        context.mTextureSampler4.applyTextureData(*param->mDepthTexture);
        context.mTextureSampler4.activate(draw_context, program->getSamplerLocation(1), -1, false);
    }

    // The color of the sun is its color scaled by its intensity.
    const sead::Color4f& dynamic_color = sky->mParam.mDynamicColor.ref();
    const f32 sun_color_scale = dynamic_color.a;
    const sead::Vector3f sun_color(dynamic_color.r * sun_color_scale,
                                   dynamic_color.g * sun_color_scale,
                                   dynamic_color.b * sun_color_scale);

    const f32 sun_size = sky->mParam.mRenderSunSize.ref();
    const f32 sun_size_scale = sead::Mathf::max(sun_size, 0.001f) * 0.0001f;
    const f32 sun_lerp = sky->mParam.mRenderSunLerp.ref() / sun_size_scale;
    const sead::Vector4f sun_info(sky->mParam.mRenderSunIntensity.ref() / sun_color_scale, sun_size,
                                  sun_lerp, (1.0f - sun_size_scale) * sun_lerp);

    const sead::Color4f& ground_color_param = sky->mParam.mGroundColor.ref();
    const sead::Vector4f ground_color(ground_color_param.r, ground_color_param.g,
                                      ground_color_param.b,
                                      1.0f - sead::Mathf::clamp(ground_color_param.a, 0.0f, 1.0f));

    sead::Matrix44f proj_inverse;
    sead::Matrix44CalcCommon<f32>::inverse(proj_inverse, *param->mProjMatrix);
    sead::Matrix34f view_inverse;
    sead::Matrix34CalcCommon<f32>::inverse(view_inverse, *param->mViewMatrix);

    const f32 near = param->mNear;
    const f32 far = param->mFar;
    const f32 depth_range = far - near;
    const sead::Vector4f near_far(near, far, depth_range, 1.0f / (depth_range * 0.001f));

    const f32 scatter_fog_near = sky->mParam.mScatterFogNear.ref();
    const f32 scatter_fog_far = sky->mParam.mScatterFogFar.ref();
    const f32 scatter_fog_range = scatter_fog_far - scatter_fog_near;
    const f32 inv_scatter_fog_range = 1.0f / scatter_fog_range;
    const sead::Vector4f scatter_fog_distance(
        inv_scatter_fog_range, inv_scatter_fog_range * scatter_fog_near,
        scatter_fog_near / depth_range, depth_range / scatter_fog_range);
    const sead::Vector4f scatter_fog_coeff(sky->mParam.mScatterFogAtten.ref(),
                                           sky->mParam.mScatterFogHorz.ref(),
                                           sky->mParam.mScatterFogDensity.ref(), 0.0f);

    const f32 adhoc_fog_near = sky->mParam.mAdhocFogNear.ref();
    const f32 adhoc_fog_far = sky->mParam.mAdhocFogFar.ref();
    const f32 adhoc_fog_range = adhoc_fog_far - adhoc_fog_near;
    const f32 inv_adhoc_fog_range = 1.0f / adhoc_fog_range;
    const sead::Vector4f normal_fog_distance(
        inv_adhoc_fog_range, inv_adhoc_fog_range * adhoc_fog_near, adhoc_fog_near / depth_range,
        depth_range / adhoc_fog_range);
    const sead::Color4f& adhoc_fog_color = sky->mParam.mAdhocFogColor.ref();
    sead::Vector4f normal_fog_coeff;
    if (adhoc_fog_color.a > 0.0f) {
        normal_fog_coeff.x = sky->mParam.mAdhocFogAttenGround.ref();
        normal_fog_coeff.y = sky->mParam.mAdhocFogAttenSky.ref();
        normal_fog_coeff.z = sky->mParam.mAdhocFogAttenMinScaleSky.ref();
    } else {
        normal_fog_coeff.x = 0.0f;
        normal_fog_coeff.y = 0.0f;
        normal_fog_coeff.z = 1.0f;
    }
    normal_fog_coeff.w = adhoc_fog_color.a;
    const sead::Vector4f normal_fog_color(adhoc_fog_color.r, adhoc_fog_color.g, adhoc_fog_color.b,
                                          1.0f);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &size->mSizeTransmittance);
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &size->mSizeIrradiance);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &size->mSizeAltitude);
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &size->mSizeSunZenithAngle);
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &size->mSizeViewZenithAngle);
    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &size->mSizeSunViewAngle);
    uniform = program->getUniform(7);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &sky->mParam.mScatteringCoeffRayleigh);
    uniform = program->getUniform(8);
    if (uniform->isValid()) {
        const f32 value = sky->mParam.mStaticMieScatteringCoeff.ref();
        uniform->setUniformNVN(draw_context, 1, &value);
    }
    uniform = program->getUniform(10);
    if (uniform->isValid()) {
        const f32 value = sky->mParam.mDynamicRayleighAmplifier.ref();
        uniform->setUniformNVN(draw_context, 1, &value);
    }
    uniform = program->getUniform(9);
    if (uniform->isValid()) {
        const f32 value = sky->mParam.mDynamicMieSymmetricalProp.ref();
        uniform->setUniformNVN(draw_context, 1, &value);
    }
    uniform = program->getUniform(11);
    if (uniform->isValid()) {
        const f32 value = sky->mParam.mDynamicMieAmplifier.ref();
        uniform->setUniformNVN(draw_context, 1, &value);
    }
    uniform = program->getUniform(12);
    if (uniform->isValid()) {
        const f32 value = param->mAdhocAmplifier;
        uniform->setUniformNVN(draw_context, 1, &value);
    }
    uniform = program->getUniform(13);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 16, &proj_inverse);
    uniform = program->getUniform(14);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 12, &view_inverse);

    const sead::Vector3f sun_dir(-sky->mParam.mSunDir.x, -sky->mParam.mSunDir.y,
                                 -sky->mParam.mSunDir.z);
    uniform = program->getUniform(15);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &sun_dir);
    uniform = program->getUniform(16);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &sun_color);
    uniform = program->getUniform(17);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &ground_color);
    uniform = program->getUniform(18);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &near_far);
    uniform = program->getUniform(19);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &sun_info);
    uniform = program->getUniform(20);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &scatter_fog_distance);
    uniform = program->getUniform(21);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &scatter_fog_coeff);
    uniform = program->getUniform(22);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &normal_fog_distance);
    uniform = program->getUniform(23);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &normal_fog_coeff);
    uniform = program->getUniform(24);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &normal_fog_color);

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

// NON_MATCHING: register allocation only; the member destructors are called on the same objects
// in the same order.
Sky::Context::~Context() {}

}  // namespace agl::pfx
