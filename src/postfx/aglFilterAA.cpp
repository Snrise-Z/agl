#include "postfx/aglFilterAA.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMatrix.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureEnum.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

namespace {

/// The values the boolean, quality and fetch type variation macros take, in the order of their
/// value index.
const char* const cMacroValues[] = {"0", "1", "2", "3", "4", "5", "6"};

/// The subpixel and edge-detection scales the fxaa_detect_edge_quarity value selects, in the
/// order of the value index.
const f32 cFxaaEdgeScale[3] = {0.2f, 0.125f, 0.1f};
const f32 cFxaaSubpixScale[3] = {0.1f, 0.0625f, 0.05f};

/// The gamma the reprojected colour is written with on an sRGB output.
constexpr f32 cSRGBGamma = 0.45454544f;

/// The diagonal of the unit square, the reprojection move limit is scaled with.
constexpr f32 cSqrt2 = 1.4142135f;

/// Converts a clip space position into the texture space of the same view: the x and y axes are
/// halved around the half texel offset and the y axis is flipped.
const sead::Matrix44f cClipToTextureMatrix(0.5f, 0.0f, 0.0f, 0.5f, 0.0f, -0.5f, 0.0f, 0.5f, 0.0f,
                                           0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);

/// The index stream of the quad triangle the FXAA passes are drawn over.
const IndexStream& getQuadTriangleIndexStream() {
    return utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
        utl::PrimitiveShape::DrawType::Solid);
}

/// Draws the indices of an index stream with the vertex attribute and shader that are active.
void drawIndexStream(DrawContext* draw_context, const IndexStream& index_stream) {
    const u32 num_indices = index_stream.getNumIndices();
    if (num_indices == 0)
        return;

    const NVNdrawPrimitive primitive = index_stream.getDrawPrimitive();
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    const NVNbufferAddress addr = nvnBufferGetAddress(index_stream.getBufferObj());
    nvnCommandBufferDrawElements(command_buffer, primitive,
                                 static_cast<NVNindexType>(index_stream.getFormat()), num_indices,
                                 addr);
}

}  // namespace

FilterAA::Context::Context() {}

// NON_MATCHING: the same members are destroyed in the same order; only the compiler's scheduling
// of the address computations and its choice of scratch register for the GPUMemBlock vtable
// pointer differ.
FilterAA::Context::~Context() {}

// NON_MATCHING: the logic is identical; only code generation differs. The compiler loads the
// identity matrices through their address instead of straight from their constant data, which
// changes the frame size and register allocation; it schedules the context address computations
// differently, folds the bounds clamp the original keeps on the program table indices, and uses
// post-increment stores for the tables the original stores with an index.
void FilterAA::initialize(const InitializeArg& arg, sead::Heap* heap) {
    mContexts.tryAllocBuffer(arg.mContextNum, heap, 8);

    for (s32 i = 0; i < mContexts.size(); ++i) {
        mContexts[i].mIsEnable = true;
        mContexts[i].mHistoryNum = 0;
        mContexts[i].mHistoryIndex = 0;

        mContexts[i].mProjectionMatrix = sead::Matrix44f::ident;
        mContexts[i].mViewMatrix = sead::Matrix34f::ident;
        mContexts[i].mPrevProjectionMatrix = sead::Matrix44f::ident;
        mContexts[i].mPrevViewMatrix = sead::Matrix34f::ident;

        mContexts[i].mGraphicsContext.setAlphaTestEnable(false);
        mContexts[i].mGraphicsContext.setDepthFunc(
            static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
        mContexts[i].mGraphicsContext.setBlendEnableMask(0);
        mContexts[i].mGraphicsContext.setDepthTestEnable(false);
        mContexts[i].mGraphicsContext.setDepthWriteEnable(false);
        mContexts[i].mGraphicsContext.setColorMask(0xf);
        mContexts[i].mGraphicsContext.setCullingMode(
            static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));

        mContexts[i].mFlags = 0;
        mContexts[i].mIsReserved0 = false;
        mContexts[i].mReserved1 = sead::Vector2f(0.0f, 0.0f);

        Context& context = mContexts[i];
        // The dummy image is a single 1x1 R32_UINT texel; the passes only bind it so the image
        // slot they do not write stays valid.
        context.mDummyTextureData.initialize_(
            TextureType::cTextureType_1D, TextureFormat::cTextureFormat_R32_uInt, 1, 1, 1, 1,
            static_cast<TextureAttribute>(0), static_cast<MultiSampleType>(0), true);
        TextureDataAccessor* dummy_texture =
            static_cast<TextureDataAccessor*>(&context.mDummyTextureData);
        dummy_texture->mSurface.calcSizeAndAlignment();
        context.mDummyTextureMemBlock.allocBuffer_(dummy_texture->mSurface.mStorageSize, heap,
                                                   dummy_texture->mSurface.mAlignment,
                                                   MemoryAttribute::CompressibleMemory);
        // The original builds, but does not use, this address here.
        GPUMemAddrBase dummy_addr(context.mDummyTextureMemBlock, 0);
        context.mDummyTextureData.setImagePtr(
            GPUMemAddrBase(context.mDummyTextureMemBlock, 0).getVoidAddr(), 0);

        context.mUniformBlock.startDeclare(6, heap);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.create(heap, 3, 1);

        context.mShaderStorageBlock.startDeclare(1, heap);
        context.mShaderStorageBlock.declare_(UniformBlock::Type_U32, 3, 0, 1);
        context.mShaderStorageBlock.create(heap, 1, 1);

        const u32 zero = 0;
        context.mShaderStorageBlock.setData_(context.mShaderStorageBlock.mGpuAddr, 0, &zero, 0, 1);
        context.mShaderStorageBlock.setData_(context.mShaderStorageBlock.mGpuAddr, 0, &zero, 1, 1);
        context.mShaderStorageBlock.setData_(context.mShaderStorageBlock.mGpuAddr, 0, &zero, 2, 1);

        const GPUMemAddrBase storage_addr(context.mShaderStorageBlock.mMemAddr,
                                          context.mShaderStorageBlock.mViewIndex *
                                              context.mShaderStorageBlock.mViewStride *
                                              context.mShaderStorageBlock.mStride);
        storage_addr.flushCPUCache(context.mShaderStorageBlock.mSize);
    }

    if (arg.mHistoryBufferSize != 0 && arg.mHistoryBufferNum != 0) {
        for (s32 i = 0; i < mContexts.size(); ++i) {
            Context& context = mContexts[i];
            for (s32 j = 0; j < arg.mHistoryBufferNum; ++j) {
                Context::History& history = context.getHistory_(j);
                history.mMemBlock.allocBuffer_(arg.mHistoryBufferSize, heap, 0x2000,
                                               MemoryAttribute::Default);
                // The original builds, but does not use, this address here.
                GPUMemAddrBase history_addr(history.mMemBlock, 0);
                history.mIsValid = false;
            }
            context.mHistoryNum = arg.mHistoryBufferNum;
            context.mHistoryIndex = 0;
        }
    }

    {
        // fxaa_luma: FETCH_TYPE 0 reads a single texel, FETCH_TYPE 5 the full filter kernel.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(73);
        const char* names[] = {"FETCH_TYPE"};
        const char* values[] = {"0"};
        mFxaaLumaPrograms[0] = program->getVariation(1, names, values);
        values[0] = "5";
        mFxaaLumaPrograms[1] = program->getVariation(1, names, values);
    }

    {
        // fxaa: FXAA_TYPE, ENABLE_ALPHA_OUT and FETCH_TYPE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(72);
        const char* names[] = {"FXAA_TYPE", "ENABLE_ALPHA_OUT", "FETCH_TYPE"};
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"0", "0", cMacroValues[fetch]};
            mFxaaPrograms[0][0][fetch] = program->getVariation(3, names, values);
        }
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"0", "1", cMacroValues[fetch]};
            mFxaaPrograms[0][1][fetch] = program->getVariation(3, names, values);
        }
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"1", "0", cMacroValues[fetch]};
            mFxaaPrograms[1][0][fetch] = program->getVariation(3, names, values);
        }
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"1", "1", cMacroValues[fetch]};
            mFxaaPrograms[1][1][fetch] = program->getVariation(3, names, values);
        }
    }

    {
        // fxaa_reprojection: FXAA_TYPE, USE_NORMALIZED_LINEAR_DEPTH, ENABLE_ALPHA_OUT and
        // FETCH_TYPE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(74);
        const char* names[] = {"FXAA_TYPE", "USE_NORMALIZED_LINEAR_DEPTH", "ENABLE_ALPHA_OUT",
                               "FETCH_TYPE"};
        for (s32 fxaa = 0; fxaa < 2; ++fxaa) {
            for (s32 normalized_depth = 0; normalized_depth < 2; ++normalized_depth) {
                for (s32 fetch = 0; fetch < 7; ++fetch) {
                    const char* values[] = {cMacroValues[fxaa], cMacroValues[normalized_depth], "0",
                                            cMacroValues[fetch]};
                    mFxaaReprojectionPrograms[fxaa][normalized_depth][0][fetch] =
                        program->getVariation(4, names, values);
                }
                for (s32 fetch = 0; fetch < 7; ++fetch) {
                    const char* values[] = {cMacroValues[fxaa], cMacroValues[normalized_depth], "1",
                                            cMacroValues[fetch]};
                    mFxaaReprojectionPrograms[fxaa][normalized_depth][1][fetch] =
                        program->getVariation(4, names, values);
                }
            }
        }
    }

    {
        // fxaa_debug: FXAA_TYPE, FETCH_TYPE and DEBUG_NO 1 to 3.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(75);
        const char* names[] = {"FXAA_TYPE", "FETCH_TYPE", "DEBUG_NO"};
        for (s32 fxaa = 0; fxaa < 2; ++fxaa) {
            for (s32 fetch = 0; fetch < 7; ++fetch) {
                const char* values[] = {cMacroValues[fxaa], cMacroValues[fetch], "1"};
                mFxaaDebugPrograms[fxaa][fetch][0] = program->getVariation(3, names, values);
                values[2] = "2";
                mFxaaDebugPrograms[fxaa][fetch][1] = program->getVariation(3, names, values);
                values[2] = "3";
                mFxaaDebugPrograms[fxaa][fetch][2] = program->getVariation(3, names, values);
            }
        }
    }

    {
        // smaa_line_detection: IS_EDGE_DETECTION_DISCARDABLE and IS_EDGE_DETECTION_OUTPUT_DEPTH.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(78);
        const char* names[] = {"IS_EDGE_DETECTION_DISCARDABLE", "IS_EDGE_DETECTION_OUTPUT_DEPTH"};
        const char* values[] = {"0", "0"};
        mSmaaLineDetectionPrograms[0][0] = program->getVariation(2, names, values);
        values[1] = "1";
        mSmaaLineDetectionPrograms[0][1] = program->getVariation(2, names, values);
        values[0] = "1";
        values[1] = "0";
        mSmaaLineDetectionPrograms[1][0] = program->getVariation(2, names, values);
        values[1] = "1";
        mSmaaLineDetectionPrograms[1][1] = program->getVariation(2, names, values);
    }

    {
        // smaa_weight_calculation: IS_WEIGHT_CALCULATION_TINY_AREA and WEIGHT_CALCULATION_QUALITY.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(79);
        const char* names[] = {"IS_WEIGHT_CALCULATION_TINY_AREA", "WEIGHT_CALCULATION_QUALITY"};
        for (s32 tiny_area = 0; tiny_area < 2; ++tiny_area) {
            const char* values[] = {cMacroValues[tiny_area], "0"};
            mSmaaWeightCalculationPrograms[tiny_area][0] = program->getVariation(2, names, values);
            values[1] = "1";
            mSmaaWeightCalculationPrograms[tiny_area][1] = program->getVariation(2, names, values);
            values[1] = "2";
            mSmaaWeightCalculationPrograms[tiny_area][2] = program->getVariation(2, names, values);
            values[1] = "3";
            mSmaaWeightCalculationPrograms[tiny_area][3] = program->getVariation(2, names, values);
        }
    }

    // smaa_compose has a single variation.
    mSmaaComposeProgram = detail::ShaderHolder::instance()->getShaderProgram(80);

    {
        // smaa_resolve: IS_REPROJECTION.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(81);
        const char* names[] = {"IS_REPROJECTION"};
        const char* values[] = {"0"};
        mSmaaResolvePrograms[0] = program->getVariation(1, names, values);
        values[0] = "1";
        mSmaaResolvePrograms[1] = program->getVariation(1, names, values);
    }

    {
        // smaac_line_detection: IS_ENCODE_POS_STORAGE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(82);
        const char* names[] = {"IS_ENCODE_POS_STORAGE"};
        const char* values[] = {"0"};
        mSmaaCLineDetectionPrograms[0] = program->getVariation(1, names, values);
        values[0] = "1";
        mSmaaCLineDetectionPrograms[1] = program->getVariation(1, names, values);
    }

    {
        // smaac_weight_calculation: IS_WEIGHT_CALCULATION_TINY_AREA, WEIGHT_CALCULATION_QUALITY
        // and IS_ENCODE_POS_STORAGE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(83);
        const char* names[] = {"IS_WEIGHT_CALCULATION_TINY_AREA", "WEIGHT_CALCULATION_QUALITY",
                               "IS_ENCODE_POS_STORAGE"};
        for (s32 quality = 0; quality < 4; ++quality) {
            const char* values[] = {"0", cMacroValues[quality], "0"};
            mSmaaCWeightCalculationPrograms[0][quality][0] =
                program->getVariation(3, names, values);
            values[2] = "1";
            mSmaaCWeightCalculationPrograms[0][quality][1] =
                program->getVariation(3, names, values);
        }
        for (s32 quality = 0; quality < 4; ++quality) {
            const char* values[] = {"1", cMacroValues[quality], "0"};
            mSmaaCWeightCalculationPrograms[1][quality][0] =
                program->getVariation(3, names, values);
            values[2] = "1";
            mSmaaCWeightCalculationPrograms[1][quality][1] =
                program->getVariation(3, names, values);
        }
    }

    {
        // smaac_utility: STEP 2 or 4.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(84);
        const char* names[] = {"STEP"};
        const char* values[] = {"2"};
        mSmaaCUtilityPrograms[0] = program->getVariation(1, names, values);
        values[0] = "4";
        mSmaaCUtilityPrograms[1] = program->getVariation(1, names, values);
    }

    if (arg.mAllocSMAAResourceTextures)
        allocSMAAResourceTextures(heap);

    mDebugTexturePage.setUp(arg.mContextNum, "FilterAA", heap);
}

// NON_MATCHING: code generation only. Every pass runs with the same target, uniforms, samplers and
// draw call as the original. The difference is that sead::Matrix44CalcCommon::multiply is not
// inlined by this compiler while the original inlines it, the uniform values the reprojection and
// the plain pass share are set once instead of once per branch, and the register allocation, the
// stack layout and the order the local objects are destroyed in differ.
void FilterAA::FXAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const {
    if (mAlphaRatio <= 0.0f) {
        utl::ImageFilter2D::drawTexture(draw_context, *arg.mColorSampler, *arg.mViewport,
                                        sead::Vector2f::ones, sead::Vector2f::zero);
        return;
    }

    Context& context = mContexts[context_index];

    const bool reprojection =
        arg.mDepthSampler != nullptr && arg.mNormalSampler != nullptr && mFxaaReprojection.ref();

    const TextureData& color_texture = arg.mColorSampler->getTextureData();
    const u32 src_width = sead::Mathu::max(static_cast<u32>(color_texture.getWidth()), 1u);
    const u32 src_height = static_cast<u32>(sead::Mathi::max(
        color_texture.getMinHeight_(), static_cast<s32>(color_texture.getHeight())));

    sead::Vector2f output_size;
    arg.mViewport->getOnFrameBufferSize(&output_size, *arg.mRenderBuffer);
    output_size.x = static_cast<f32>(static_cast<u32>(output_size.x));
    output_size.y = static_cast<f32>(static_cast<u32>(output_size.y));

    // When the output is smaller than the input the effect is rendered into a temporary target at
    // the input resolution and scaled back afterwards. The temporary target needs its own render
    // buffer, which is only created when the output buffer has no depth target to share (or the
    // depth test is disabled entirely).
    const bool need_temp_target =
        mAllowTemporaryTarget &&
        (static_cast<s32>(output_size.x) != static_cast<s32>(src_width) ||
         static_cast<s32>(output_size.y) != static_cast<s32>(src_height)) &&
        (mDepthMaskFunc.ref() == 7 || arg.mRenderBuffer->getRenderTargetDepth() == nullptr);

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    RenderTargetColor temp_target_color;
    RenderBuffer temp_render_buffer;
    sead::Viewport temp_viewport;
    TextureData* temp_target_texture = nullptr;
    const RenderBuffer* target_render_buffer = arg.mRenderBuffer;
    const sead::Viewport* target_viewport = arg.mViewport;
    sead::Vector2f work_size = output_size;

    if (need_temp_target) {
        work_size = sead::Vector2f(static_cast<f32>(src_width), static_cast<f32>(src_height));
        temp_target_texture = allocator->alloc(
            draw_context, sead::SafeString("temp_target"),
            arg.mRenderBuffer->getRenderTargetColor(0)->getTextureFormat(), src_width, src_height,
            1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        temp_target_color.applyTextureData(*temp_target_texture);
        temp_render_buffer.setRenderTargetColorNullAll();
        temp_render_buffer.setRenderTargetDepth(nullptr);
        temp_render_buffer.setVirtualSize(work_size);
        temp_render_buffer.setPhysicalArea(0.0f, 0.0f, work_size.x, work_size.y);
        temp_viewport.set(0.0f, 0.0f, work_size.x, work_size.y);
        temp_render_buffer.setRenderTargetColor(0, &temp_target_color);
        target_render_buffer = &temp_render_buffer;
        target_viewport = &temp_viewport;
    }

    // The uniforms are normalized with the resolution the FXAA pass runs at.
    const f32 inv_width = 1.0f / work_size.x;
    const f32 inv_height = 1.0f / work_size.y;
    const sead::Vector4f texel_size(inv_width, inv_height, inv_width * 0.5f, inv_height * 0.5f);
    const sead::Vector4f texel_step(inv_width * 0.5f, inv_height * 0.5f, inv_width * 0.15f,
                                    inv_height * 0.15f);
    const sead::Vector4f luminance(mLuminanceWeight.x, mLuminanceWeight.y, mLuminanceWeight.z,
                                   0.0f);

    f32 edge_scale = 1.0f;
    f32 subpix_scale = 1.0f;
    const u32 detect_quality = static_cast<u32>(mFxaaDetectEdgeQuality.ref());
    if (detect_quality < 3) {
        edge_scale = cFxaaEdgeScale[detect_quality];
        subpix_scale = cFxaaSubpixScale[detect_quality];
    }
    const f32 fetch_scale = static_cast<u32>(mFxaaFetchTextureQuality.ref()) > 4 ? 1.5f : 1.0f;
    const sead::Vector4f edge_params(edge_scale * fetch_scale, subpix_scale * fetch_scale, 1.0f,
                                     1.0f);
    const sead::Vector4f span_params(mSubpixParam.ref(), mMaxSpan.ref(),
                                     1.0f / (mSpanMultiply.ref() * 8.0f),
                                     mSpanMinimum.ref() * 0.1f);
    const f32 alpha_out = 1.0f - mAlphaRatio;
    const f32 gamma = mBindAllTargets ? cSRGBGamma : 1.0f;

    u32 fetch = static_cast<u32>(mFxaaFetchTextureQuality.ref());
    if (fetch >= 7)
        fetch = 0;
    u32 debug_no = static_cast<u32>(mDebugNo) - 1;
    if (debug_no >= 3)
        debug_no = 0;

    // The colour is copied into a sampler the FXAA program reads.
    context.mTextureSampler0.applyTextureData(color_texture);

    // The luminance map the pass can work on: the caller may provide one, otherwise it is
    // rendered into a texture first.
    TextureData* allocated_luminance_texture = nullptr;
    if (mUseLuminanceMap) {
        const TextureData* luminance_texture = arg.mLuminanceTextureData;
        if (luminance_texture == nullptr) {
            allocated_luminance_texture = allocator->alloc(
                draw_context, sead::SafeString("luma"), TextureFormat::cTextureFormat_R8_uNorm,
                static_cast<u32>(work_size.x), static_cast<u32>(work_size.y), 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(mAllocateType), true,
                false);
            luminance_texture = allocated_luminance_texture;
            context.mRenderTargetColor.applyTextureData(*luminance_texture);
            context.mRenderBuffer.setRenderTargetColorNullAll();
            context.mRenderBuffer.setRenderTargetDepth(nullptr);
            context.mRenderBuffer.setVirtualSize(work_size);
            context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, work_size.x, work_size.y);
            context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
            context.mRenderBuffer.bind(draw_context);
            sead::Viewport luma_viewport(context.mRenderBuffer);
            luma_viewport.apply(draw_context, context.mRenderBuffer);
            drawLuminanceMap_(draw_context, &context.mTextureSampler0, work_size,
                              static_cast<u32>(work_size.x), mFxaaFetchTextureQuality.ref(), false,
                              edge_params, span_params);
            context.mRenderTargetColor.invalidateGPUCache(draw_context);
        }
        context.mTextureSampler1.applyTextureData(*luminance_texture);
    }

    if (mBindAllTargets)
        target_render_buffer->bind_(draw_context, 0xff);
    else
        target_render_buffer->bind(draw_context);
    target_viewport->apply(draw_context, *target_render_buffer);

    f32 depth_reference = 0.0f;
    if (mDepthMaskFunc.ref() != 7 && target_render_buffer->getRenderTargetDepth() != nullptr) {
        if (mDepthMaskFunc.ref() <= 6)
            context.mGraphicsContext.setDepthFunc(
                static_cast<sead::Graphics::DepthFunc>(mDepthMaskFunc.ref() + 1));
        context.mGraphicsContext.setDepthTestEnable(true);
        context.mGraphicsContext.apply(draw_context);
        depth_reference = mDepthMaskReference.ref();
    }

    const u32 fxaa_type = mUseLuminanceMap ? 1 : 0;
    const u32 alpha_out_type = mAlphaRatio != 1.0f ? 1 : 0;

    ShaderProgram* program;
    if (mDebugNo != 0) {
        program = mFxaaDebugPrograms[fxaa_type][fetch][debug_no];
    } else if (reprojection) {
        const u32 normalized_depth = arg.mUseNormalizedLinearDepth ? 1 : 0;
        program = mFxaaReprojectionPrograms[fxaa_type][normalized_depth][alpha_out_type][fetch];
    } else {
        program = mFxaaPrograms[fxaa_type][alpha_out_type][fetch];
    }

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &texel_size);
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &texel_step);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &luminance);
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &edge_params);
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &span_params);

    sead::Matrix44f reprojection_matrix = sead::Matrix44f::ident;
    sead::Vector4f reprojection_row(0.0f, 0.0f, 0.0f, 0.0f);
    sead::Vector4f projection_view_row(0.0f, 0.0f, 0.0f, 0.0f);
    sead::Vector4f reprojection_size(0.0f, 0.0f, 0.0f, 0.0f);

    if (reprojection) {
        sead::Matrix44f projection_view;
        sead::Matrix44CalcCommon<float>::multiply(projection_view, context.mProjectionMatrix,
                                                  sead::Matrix44f(context.mViewMatrix));
        sead::Matrix44f inverse_projection_view;
        sead::Matrix44CalcCommon<float>::inverse(inverse_projection_view, projection_view);
        sead::Matrix44f prev_projection_view;
        sead::Matrix44CalcCommon<float>::multiply(prev_projection_view,
                                                  context.mPrevProjectionMatrix,
                                                  sead::Matrix44f(context.mPrevViewMatrix));
        sead::Matrix44f prev_texture_projection;
        sead::Matrix44CalcCommon<float>::multiply(prev_texture_projection, cClipToTextureMatrix,
                                                  prev_projection_view);
        sead::Matrix44CalcCommon<float>::multiply(reprojection_matrix, prev_texture_projection,
                                                  inverse_projection_view);

        reprojection_row = inverse_projection_view.getRow(0);
        reprojection_row.x = gamma;
        projection_view_row = projection_view.getRow(0);

        const TextureData& normal_texture = arg.mNormalSampler->getTextureData();
        const u32 normal_width = sead::Mathu::max(static_cast<u32>(normal_texture.getWidth()), 1u);
        const u32 normal_height = static_cast<u32>(sead::Mathi::max(
            normal_texture.getMinHeight_(), static_cast<s32>(normal_texture.getHeight())));
        const f32 move_limit = mFxaaReprojectionMoveLimit.ref();
        const f32 move_scale = cSqrt2 / move_limit;
        reprojection_size =
            sead::Vector4f(static_cast<f32>(normal_width), static_cast<f32>(normal_height),
                           static_cast<f32>(normal_width) * move_scale,
                           static_cast<f32>(normal_height) * move_scale);
    }

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &alpha_out);
    uniform = program->getUniform(7);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &gamma);

    if (reprojection) {
        uniform = program->getUniform(8);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 16, &reprojection_matrix);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &reprojection_size);
        uniform = program->getUniform(9);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &reprojection_row);
        uniform = program->getUniform(10);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &projection_view_row);
        uniform = program->getUniform(11);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &depth_reference);

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
        context.mTextureSampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);
        arg.mNormalSampler->activate(draw_context, program->getSamplerLocation(4), -1, false);
        arg.mDepthSampler->activate(draw_context, program->getSamplerLocation(3), -1, false);
    } else {
        uniform = program->getUniform(11);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &depth_reference);

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
        if (mUseLuminanceMap)
            context.mTextureSampler1.activate(draw_context, program->getSamplerLocation(1), -1,
                                              false);
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, getQuadTriangleIndexStream());

    if (allocated_luminance_texture != nullptr)
        allocator->free(allocated_luminance_texture);

    // Scale the temporary target back into the output buffer.
    if (target_render_buffer != arg.mRenderBuffer) {
        TextureSampler sampler;
        if (mBindAllTargets)
            arg.mRenderBuffer->bind_(draw_context, 0xff);
        else
            arg.mRenderBuffer->bind(draw_context);
        arg.mViewport->apply(draw_context, *arg.mRenderBuffer);
        sampler.applyTextureData(*temp_target_texture);
        utl::ImageFilter2D::drawTextureQuadTriangle(draw_context, sampler);
        allocator->free(temp_target_texture);
    }
}

}  // namespace agl::pfx
