#include "postfx/aglFlareFilter.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglParameterObj.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

FlareFilter::Context::Context() {}

FlareFilter::Context::~Context() {}

// NON_MATCHING: the same operations in the same order; only the order in which the compiler
// materialises the two arguments of the inlined NVNtexture_::operator= calls differs.
void FlareFilter::Tex::refer(DrawContext*, const TextureData* texture_data) const {
    const u16 surface_width = texture_data->getWidth();
    const s32 min_height = texture_data->getMinHeight_();
    const u16 surface_height = texture_data->getHeight();
    const bool is_depth = texture_data->isDepthFormat();

    mTextureData = texture_data;
    mIsDepth = is_depth;

    mTextureSampler.applyTextureData(*texture_data);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 1;
    mTextureSampler.setDirtyFlag(4);

    const u32 width = surface_width > 1 ? surface_width : 1;
    const u32 height = min_height > surface_height ? min_height : surface_height;

    mRenderBuffer.setRenderTargetColorNullAll();
    mRenderBuffer.setRenderTargetDepth(nullptr);

    if (mIsDepth) {
        mRenderTargetDepth.applyTextureData(*mTextureData);
        mRenderBuffer.setVirtualSize(sead::Vector2f(width, height));
        mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width, height);
        mRenderBuffer.setRenderTargetDepth(&mRenderTargetDepth);
    } else {
        mRenderTargetColor.applyTextureData(*mTextureData);
        mRenderBuffer.setVirtualSize(sead::Vector2f(width, height));
        mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width, height);
        mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    }

    mWidth = width;
    mHeight = height;
    mViewport.setByFrameBuffer(mRenderBuffer);
}

namespace {

const s32 cGhostColorNum = 8;

const char* const cGhostColorNames[cGhostColorNum] = {
    "ghost_color_0", "ghost_color_1", "ghost_color_2", "ghost_color_3",
    "ghost_color_4", "ghost_color_5", "ghost_color_6", "ghost_color_7",
};

}  // namespace

FlareFilterParameter::FlareFilterParameter() {}

FlareFilterParameter::~FlareFilterParameter() = default;

// NON_MATCHING: register allocation only; the ghost color buffer setup and initialization are
// the same operations as the original.
void FlareFilterParameter::initialize(utl::IParameterObj* param_obj, sead::Heap* heap) {
    mColor.init(sead::Color4f(1.0f, 1.0f, 1.0f, 0.9f), "color", "全体の色", param_obj);
    mBlurAfterFlare.init(false, "blur_after_flare", "ブラーを最後にする", param_obj);
    mIsEnableThreshold.init(true, "is_enable_threshold", "高輝度バッファを内部生成する", param_obj);
    mThreshold.init(0.5f, "threshold", "高輝度バッファ閾値（輝度）", param_obj);
    mGhostNum.init(6, "ghost_num", "ゴースト数", param_obj);
    mGhostDispersal.init(0.33f, "ghost_dispersal", "ゴースト分離幅", param_obj);

    mGhostColor.tryAllocBuffer(cGhostColorNum, heap);
    utl::Parameter<sead::Color4f>* ghost_color = mGhostColor.getBufferPtr();
    const char* const* ghost_color_name = cGhostColorNames;
    for (s32 i = mGhostColor.size(); i != 0; i--) {
        ghost_color->init(sead::Color4f::cWhite, *ghost_color_name, *ghost_color_name, param_obj);
        ghost_color++;
        ghost_color_name++;
    }

    mIsEnableHalo.init(true, "is_enable_halo", "ハロ有効", param_obj);
    mHaloWidth.init(0.56f, "halo_width", "ハロ位置", param_obj);
    mHaloColor.init(sead::Color4f::cWhite, "halo_color", "ハロ色", param_obj);
    mIsEnableChromaDistortion.init(true, "is_enable_chroma_distortion", "色収差有効", param_obj);
    mChromaDistortion.init(sead::Vector3f(-0.01f, 0.01f, 0.03f), "chroma_distortion",
                           "色収差（ XYZ が RGB に対応）", param_obj);
    mChromaDistortionScale.init(-2.8f, "chroma_distortion_scale", "色収差スケール", param_obj);
}

namespace {

/// The flare pattern program; its variations select the ghost count, the halo and the chromatic
/// distortion.
const s32 cFlareProgramIndex = 139;

/// The program that copies and blurs the flare textures; its variations select the copy or blur
/// mode, the flips, the tint and the blur quality.
const s32 cFilterProgramIndex = 140;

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

/// Releases the texture a flare render target was referred with.
void releaseTex(const FlareFilter::Tex& tex) {
    if (tex.mIsValid)
        utl::DynamicTextureAllocator::instance()->free(tex.mTextureData);
    tex.mTextureData = nullptr;
    tex.mIsValid = false;
    tex.mIsReduce = false;
}

}  // namespace

FlareFilter::FlareFilter() : utl::IParameterIO("aglflr", 1) {
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
}

FlareFilter::~FlareFilter() {
    Context* contexts = mWorkContexts.getBufferPtr<Context>();
    for (u32 i = 0, context_num = static_cast<u32>(mWorkContexts.size()); i < context_num; ++i)
        releaseTex(contexts[i].mTex[2]);
}

// NON_MATCHING: identical logic and calls; only the order in which the compiler schedules the
// independent graphics state stores around the DebugTexturePage setup and the register allocation
// of the context count differ.
void FlareFilter::initialize(s32 context_num, sead::Heap* heap) {
    initializeContextParameterBuffer(context_num, false, heap);

    mEnable.init(true, "enable", "有効", &mContextObjs[0]);
    addObj(&mContextObjs[0], "flare_filter");
    copyParameterToAllContext(0);

    mFlareGraphicsContext.setBlendEnable(0, false);

    mCompositeGraphicsContext.setBlendEnable(0, true);
    mCompositeGraphicsContext.setBlendFactor(0, static_cast<sead::Graphics::BlendFactor>(2),
                                             static_cast<sead::Graphics::BlendFactor>(2));

    mFlareGraphicsContext.setDepthTestEnable(false);
    mFlareGraphicsContext.setDepthWriteEnable(false);
    mCompositeGraphicsContext.setDepthTestEnable(false);
    mCompositeGraphicsContext.setDepthWriteEnable(false);
    mCompositeGraphicsContext.setBlendEquation(0, static_cast<sead::Graphics::BlendEquation>(1));

    mDebugTexturePage.setUp(context_num, "FlareFilter", heap);
}

void FlareFilter::calc() {}

void FlareFilter::calcGPU() const {}

void FlareFilter::calcViewGPU(s32) const {}

// NON_MATCHING: the view mask test is folded into a single bitwise test of the mask and the
// selected view instead of testing the mask and the view separately (as in the original), which
// saves one instruction; the behaviour is the same.
void FlareFilter::calcView(s32 view_index, const cull::ViewFrustumCulling& frustum) {
    if (!mEnable.ref())
        return;
    if (!isViewEnabled(view_index))
        return;

    Context& context = mContexts.getBuffer<Context>()[view_index];
    static_cast<cull::ViewFrustumCulling&>(context) = frustum;
}

// NON_MATCHING: identical logic, call order and arguments; the compiler folds the view mask test
// into one bitwise test, allocates the function's registers differently so the frame is smaller
// and re-computes the context address when the flare textures are released.
void FlareFilter::draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                       const sead::Viewport&, const TextureData& texture_data, s32 reduce_num,
                       s32 blur_num) const {
    if (!mEnable.ref())
        return;
    if (!isViewEnabled(view_index))
        return;

    Context& context = mContexts.getBuffer<Context>()[view_index];
    context.mTex[0].refer(draw_context, render_buffer.getRenderTargetColor(0));
    drawToFlareBuffer(draw_context, view_index, texture_data, reduce_num, blur_num);

    mCompositeGraphicsContext.apply(draw_context);
    drawCopy_(draw_context, context.mTex[0], context.mTex[3], false, false, false, 0.5f, 1.0f,
              sead::Color4f::cWhite);

    releaseTex(context.mTex[3]);
    releaseTex(context.mTex[0]);
}

// NON_MATCHING: identical logic, call order and arguments; the compiler keeps the many local
// pointers (the source, the blur destination and the temporary), the loop counters and the
// selection flags in different registers, so the instruction scheduling, the loop shapes and the
// frame layout differ from the original.
void FlareFilter::drawToFlareBuffer(DrawContext* draw_context, s32 view_index,
                                    const TextureData& texture_data, s32 reduce_num,
                                    s32 blur_num) const {
    if (!mEnable.ref())
        return;
    if (!isViewEnabled(view_index))
        return;

    const FlareFilterParameter* param = mContextParameters[mMask & view_index];
    Context& context = mContexts.getBuffer<Context>()[view_index];
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    context.mTex[1].refer(draw_context, &texture_data);
    mFlareGraphicsContext.apply(draw_context);

    // The flare is generated from the source texture through a chain of reduced copies.
    const Tex* flare_src = &context.mTex[1];
    if (reduce_num >= 1) {
        for (s32 i = 0; i < reduce_num; ++i) {
            const Tex* src = i == 0       ? &context.mTex[1] :
                             (i & 1) != 0 ? &context.mTex[5] :
                                            &context.mTex[4];
            Tex* dst = (i & 1) != 0 ? &context.mTex[4] : &context.mTex[5];

            TextureData* texture = allocator->alloc(
                draw_context, sead::SafeString("reduce_temp"), static_cast<TextureFormat>(26),
                src->mWidth / 2, src->mHeight / 2, 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
            dst->refer(draw_context, texture);
            dst->mIsValid = true;
            dst->mIsReduce = false;
            drawCopy_(draw_context, *dst, *src, true, i == 0,
                      i == reduce_num - 1 && param->mIsEnableThreshold.ref(),
                      param->mThreshold.ref(), 1.0f, sead::Color4f::cWhite);
            if (i != 0)
                releaseTex(*src);
            flare_src = dst;
        }
    }

    // The blur is optionally applied before or after the flare pattern is blended in.
    if (!param->mBlurAfterFlare.ref()) {
        mFlareGraphicsContext.apply(draw_context);
        if (blur_num >= 1) {
            for (s32 i = 0; i < blur_num; ++i) {
                const Tex* src;
                Tex* work;
                if (!context.mTex[4].mIsValid && !context.mTex[5].mIsValid) {
                    // Neither buffer holds a reduced copy yet, so the blur starts from the
                    // original source and accumulates into the first buffer.
                    TextureData* texture = allocator->alloc(
                        draw_context, sead::SafeString("blur_temp"), static_cast<TextureFormat>(26),
                        context.mTex[1].mWidth, context.mTex[1].mHeight, 1, nullptr,
                        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
                    context.mTex[5].refer(draw_context, texture);
                    context.mTex[5].mIsValid = true;
                    context.mTex[5].mIsReduce = false;
                    src = &context.mTex[1];
                    work = &context.mTex[4];
                    flare_src = &context.mTex[5];
                } else {
                    // Blur the reduced copy that is present and write the result back into it.
                    src = context.mTex[4].mIsValid ? &context.mTex[4] : &context.mTex[5];
                    work = context.mTex[4].mIsValid ? &context.mTex[5] : &context.mTex[4];
                    flare_src = src;
                }

                TextureData* texture = allocator->alloc(
                    draw_context, sead::SafeString("blur_temp"), static_cast<TextureFormat>(26),
                    src->mWidth, src->mHeight, 1, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
                work->refer(draw_context, texture);
                work->mIsValid = true;
                work->mIsReduce = false;
                drawBlur_(draw_context, *work, *src, 2, false, false, 1.0f, sead::Color4f::cWhite);
                drawBlur_(draw_context, *flare_src, *work, 2, true, false, 1.0f,
                          sead::Color4f::cWhite);
                releaseTex(*work);
            }
        }
    }

    // Render the flare pattern into the flare buffer of the view.
    Tex& flare = context.mTex[3];
    TextureData* flare_texture = allocator->alloc(
        draw_context, sead::SafeString("flare_buffer"), static_cast<TextureFormat>(26),
        flare_src->mWidth, flare_src->mHeight, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    flare.refer(draw_context, flare_texture);
    flare.mIsValid = true;
    flare.mIsReduce = false;
    flare.mRenderBuffer.bind(draw_context);
    flare.mViewport.apply(draw_context, flare.mRenderBuffer);
    mFlareGraphicsContext.apply(draw_context);

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cFlareProgramIndex);
    s32 variation = program->getVariationMacros()[0].mVariationNum * param->mGhostNum.ref();
    if (param->mIsEnableHalo.ref())
        variation += program->getVariationMacros()[1].mVariationNum;
    if (param->mIsEnableChromaDistortion.ref())
        variation += program->getVariationMacros()[2].mVariationNum;
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    sead::Color4f color = param->mColor.ref();
    color *= color.a;
    sead::Color4f halo_color = param->mHaloColor.ref();
    halo_color *= halo_color.a;
    sead::Vector3f chroma = param->mChromaDistortion.ref();
    chroma *= param->mChromaDistortionScale.ref();

    const f32 ghost_dispersal = param->mGhostDispersal.ref();
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &ghost_dispersal);

    const f32 halo_width = param->mHaloWidth.ref();
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &halo_width);

    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &halo_color);

    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &chroma);

    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &color);

    flare_src->mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    uniform = program->getUniform(1);
    for (s32 i = 0, ghost_num = param->mGhostColor.size(); i < ghost_num; ++i) {
        sead::Color4f ghost = param->mGhostColor[i].ref();
        ghost *= ghost.a;
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, i * 4, &ghost);
    }

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    flare.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

    // The blur is optionally applied to the finished flare.
    if (param->mBlurAfterFlare.ref()) {
        mFlareGraphicsContext.apply(draw_context);
        if (blur_num >= 1) {
            for (s32 i = 0; i < blur_num; ++i) {
                Tex* work = context.mTex[4].mIsValid ? &context.mTex[5] : &context.mTex[4];

                TextureData* texture = allocator->alloc(
                    draw_context, sead::SafeString("blur_temp"), static_cast<TextureFormat>(26),
                    context.mTex[3].mWidth, context.mTex[3].mHeight, 1, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
                work->refer(draw_context, texture);
                work->mIsValid = true;
                work->mIsReduce = false;
                drawBlur_(draw_context, *work, context.mTex[3], 2, false, false, 1.0f,
                          sead::Color4f::cWhite);
                drawBlur_(draw_context, context.mTex[3], *work, 2, true, false, 1.0f,
                          sead::Color4f::cWhite);
                releaseTex(*work);
            }
        }
    }

    releaseTex(*flare_src);
    releaseTex(context.mTex[1]);
}

// NON_MATCHING: the same instructions in the same order; the compiler places the three shader
// parameter temporaries (the texel size and the two scalar copies) at different offsets in the
// stack frame than the original.
void FlareFilter::drawCopy_(DrawContext* draw_context, const Tex& dst, const Tex& src, bool flip_x,
                            bool flip_y, bool tint, f32 alpha, f32 scale,
                            const sead::Color4f& color) const {
    dst.mRenderBuffer.bind(draw_context);
    dst.mViewport.apply(draw_context, dst.mRenderBuffer);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cFilterProgramIndex);
    s32 variation =
        program->getVariationMacros()[0].mVariationNum * (flip_x ? 3 : 0) +
        program->getVariationMacros()[2].mVariationNum * !(color == sead::Color4f::cWhite) +
        program->getVariationMacros()[3].mVariationNum * flip_y +
        program->getVariationMacros()[4].mVariationNum * tint;
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(src.mWidth),
                                    1.0f / static_cast<f32>(src.mHeight));
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    uniform = program->getUniform(1);
    const f32 scale_value = scale;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &scale_value);

    uniform = program->getUniform(2);
    const f32 alpha_value = alpha;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &alpha_value);

    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &color);

    src.mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    dst.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

void FlareFilter::releaseFlareBuffer(s32 view_index) const {
    releaseTex(mContexts.getBuffer<Context>()[view_index].mTex[3]);
}

// NON_MATCHING: the same instructions in the same order; the compiler places the two shader
// parameter temporaries (the texel size and the scalar copy) at different offsets in the stack
// frame than the original.
void FlareFilter::drawBlur_(DrawContext* draw_context, const Tex& dst, const Tex& src, s32 quality,
                            bool macro1_on, bool macro3_on, f32 scale,
                            const sead::Color4f& color) const {
    dst.mRenderBuffer.bind(draw_context);
    dst.mViewport.apply(draw_context, dst.mRenderBuffer);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cFilterProgramIndex);
    s32 variation =
        program->getVariationMacros()[0].mVariationNum * (quality == 1 ? 1 : 2) +
        program->getVariationMacros()[1].mVariationNum * macro1_on +
        program->getVariationMacros()[2].mVariationNum * !(color == sead::Color4f::cWhite) +
        program->getVariationMacros()[3].mVariationNum * macro3_on;
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(src.mWidth),
                                    1.0f / static_cast<f32>(src.mHeight));
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    uniform = program->getUniform(1);
    const f32 scale_value = scale;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &scale_value);

    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &color);

    src.mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    dst.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

void FlareFilter::drawDebug(DrawContext*, s32) const {}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the flare filter in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::FlareFilter,
                                                agl::pfx::FlareFilterParameter>;
