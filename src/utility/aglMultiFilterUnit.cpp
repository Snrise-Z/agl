#include "utility/aglMultiFilterUnit.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIOEventListener.h>
#include <math/seadBoundBox.h>
#include <mc/seadCoreInfo.h>
#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglBlurFilter.h"
#include "utility/aglChangeFormat.h"
#include "utility/aglColorCorrectionFilter.h"
#include "utility/aglColorDrift.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglExpandFilter.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglMultiFilter.h"
#include "utility/aglMultiFilterDrawContext.h"
#include "utility/aglMultiFilterResultInfo.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglReduceFilter.h"
#include "utility/aglTrimming.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::utl {

namespace {

/// The shader program the reduce filter draws with; the variation is selected by the scale.
constexpr s32 cReduceProgramIndex = 92;

/// The shader program the expand filter draws with; the variation is selected by the scale.
constexpr s32 cExpandProgramIndex = 93;

/// Draws the indices of an index stream with the vertex attribute and shader that are active.
void drawIndexStream(agl::DrawContext* draw_context, const agl::IndexStream& index_stream) {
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

sead::SafeString MultiFilterUnit::getFilterName(FilterType type) {
    sead::SafeString filter_name[] = {
        "reduce", "expand", "blur", "color_correction", "change_format", "color_drift", "trimming",
    };
    return filter_name[static_cast<u32>(type)];
}

MultiFilterUnit::MultiFilterUnit(FilterType type, int index)
    : sead::TListNode<MultiFilterUnit*>(this), mFilterType(type),
      mFilterId((static_cast<u32>(type) << 8) + 0x100 | (index + 1)),
      mEnable(false, "enable", "有効", &mParamObj), mActive(false, "active", "active", &mParamObj),
      mSaveIndex(-1, "save_index", "save_index", &mParamObj) {
    addObj(&mParamObj, "param_array");
}

MultiFilterUnit::~MultiFilterUnit() {}

MultiFilterUnit* MultiFilterUnit::create(FilterType type, int index, sead::Heap* heap) {
    switch (type) {
    case FilterType::cFilterType_Reduce:
        return new (heap) ReduceFilter(index);
    case FilterType::cFilterType_Expand:
        return new (heap) ExpandFilter(index);
    case FilterType::cFilterType_Blur:
        return new (heap) BlurFilter(index);
    case FilterType::cFilterType_ColorCorrection:
        return new (heap) ColorCorrectionFilter(index);
    case FilterType::cFilterType_ChangeFormat:
        return new (heap) ChangeFormat(index);
    case FilterType::cFilterType_ColorDrift:
        return new (heap) ColorDrift(index);
    case FilterType::cFilterType_Trimming:
        return new (heap) Trimming(index);
    default:
        return nullptr;
    }
}

void MultiFilterUnit::initialize(MultiFilter* filter, sead::TList<MultiFilterUnit*>* list,
                                 sead::Heap* heap) {
    mMultiFilter = filter;
    mpInactiveList = list;
    list->pushBack(this);
    doInitialize_(heap);
}

void MultiFilterUnit::destroy() {
    inactivate();
    doDestroy_();
    delete this;
}

void MultiFilterUnit::inactivate() {
    mpInactiveList->pushFront(this);
    mActive = false;
    doResetParameters_();
}

void MultiFilterUnit::activate() {
    mMultiFilter->mActiveFilterList.pushBack(this);
    mEnable = true;
    mActive = true;
}

BlurFilter::BlurFilter(int index)
    : MultiFilterUnit(FilterType::cFilterType_Blur, index),
      mBlurType(4, "blur_type", "ブラータイプ", &mParamObj),
      mBlurNum(1, "blur_num", "ブラー反復回数", &mParamObj),
      mGaussianKernel(9, "gaussian_kernel", "ガウシアンカーネル", &mParamObj) {}

BlurFilter::~BlurFilter() {}

void BlurFilter::doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const {
    // The gaussian_kernel parameter holds the kernel size. Only the odd sizes pick one of the six
    // presets, every other value keeps the default preset.
    ImageFilter2D::GaussianKernel kernel;
    switch (mGaussianKernel.ref()) {
    case 3:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(0);
        break;
    case 5:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(1);
        break;
    case 7:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(2);
        break;
    case 9:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(3);
        break;
    case 11:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(4);
        break;
    case 13:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(5);
        break;
    default:
        kernel = static_cast<ImageFilter2D::GaussianKernel>(3);
        break;
    }

    for (s32 i = 0; i < mBlurNum.ref(); i++)
        drawBlur_(draw_context, context, static_cast<BlurType>(mBlurType.ref()), kernel);
}

// NON_MATCHING: register allocation and instruction scheduling only; the same source texture is
// selected, the same output size is clamped and the same dynamic texture, render target, render
// buffer and sampler are set up before the blur draw, and the blur-type switch and the recursive XY
// draw call the same functions with the same arguments. The source texture is picked with a
// separate conditional select instead of being folded into the load of the result texture.
void BlurFilter::drawBlur_(agl::DrawContext* draw_context, MultiFilterDrawContext* context,
                           BlurType type, ImageFilter2D::GaussianKernel kernel) const {
    agl::TextureData* prev_texture = context->mResultTexture;
    agl::TextureData* src_texture = prev_texture != nullptr ? prev_texture : context->mSrcTexture;

    const s32 width = sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
    const s32 height = sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight());

    agl::TextureData* texture =
        context->mTextureCache.alloc(draw_context, "MultiFilterBlur", context->mFormat, width,
                                     height, 1, nullptr, DynamicTextureCache::AllocateType(), true);
    context->mResultTexture = texture;

    context->mRenderTargetColor.applyTextureData(*texture);

    const sead::Vector2f size(static_cast<f32>(width), static_cast<f32>(height));
    context->mRenderBuffer.setVirtualSize(size);
    context->mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f::zero, size));
    context->mSampler.applyTextureData(*src_texture);

    const s32 core_id = sead::CoreInfo::getCurrentCoreId();
    if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed()) {
        context->mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(context->mRenderBuffer);
        viewport.apply(draw_context, context->mRenderBuffer);

        switch (type) {
        case BlurType::cBlurType_X:
            ImageFilter2D::drawBlur(draw_context, context->mSampler, viewport,
                                    ImageFilter2D::BlurType::cBlurType_X, sead::Vector2f::zero,
                                    sead::Vector2f::ones, sead::Vector2f::zero);
            break;
        case BlurType::cBlurType_Y:
        case BlurType::cBlurType_All:
            ImageFilter2D::drawGaussian(draw_context, context->mSampler, viewport, kernel, true,
                                        true, sead::Vector2f::zero);
            break;
        case BlurType::cBlurType_XY:
            ImageFilter2D::drawGaussian(draw_context, context->mSampler, viewport, kernel, false,
                                        true, sead::Vector2f::zero);
            break;
        }

        context->mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (prev_texture != nullptr)
        context->mTextureCache.free(prev_texture);

    if (context->mCompSelChanged) {
        context->mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, context->mAlphaCompSel);
        context->mCompSelChanged = false;
    }

    if (type == BlurType::cBlurType_All)
        drawBlur_(draw_context, context, BlurType::cBlurType_XY, kernel);
}

void BlurFilter::doResetParameters_() {
    mBlurType = 4;
    mBlurNum = 1;
    mGaussianKernel = 9;
}

void BlurFilter::doGenMessage_(sead::hostio::Context* context) {
    mBlurNum.genMessageParameter(context, "Min=-0, Max=10");
}

ChangeFormat::ChangeFormat(int index)
    : MultiFilterUnit(FilterType::cFilterType_ChangeFormat, index),
      mFormat(4, "format", "フォーマット", &mParamObj), mCompSelR(0, "comp_sel_r", "R", &mParamObj),
      mCompSelG(1, "comp_sel_g", "G", &mParamObj), mCompSelB(2, "comp_sel_b", "B", &mParamObj),
      mCompSelA(5, "comp_sel_a", "A", &mParamObj) {}

ChangeFormat::~ChangeFormat() {}

// The dropdown of the format parameter maps to the texture formats and the component selection of
// the output texture; values outside the table keep the natural channel.
// NON_MATCHING: register allocation and instruction scheduling only; the conditional format
// selection is ordered differently relative to reading the component selection parameters,
// without affecting the behaviour.
void ChangeFormat::doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const {
    static const agl::TextureFormat cFormatTable[] = {
        agl::TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,
        agl::TextureFormat::cTextureFormat_R5_G6_B5_uNorm,
        agl::TextureFormat::cTextureFormat_R8_G8_uNorm,
        agl::TextureFormat::cTextureFormat_R8_uNorm,
        agl::TextureFormat::cTextureFormat_R11_G11_B10_float,
    };
    static const agl::TextureCompSel cCompSelTable[] = {
        agl::TextureCompSel::cTextureCompSel_R,    agl::TextureCompSel::cTextureCompSel_G,
        agl::TextureCompSel::cTextureCompSel_B,    agl::TextureCompSel::cTextureCompSel_A,
        agl::TextureCompSel::cTextureCompSel_Zero, agl::TextureCompSel::cTextureCompSel_One,
    };

    const s32 format = mFormat.ref();
    const agl::TextureFormat format_value =
        static_cast<u32>(format) < 5 ? cFormatTable[format] : context->mFormat;

    const s32 comp_sel_r = mCompSelR.ref();
    const agl::TextureCompSel comp_sel0 = static_cast<u32>(comp_sel_r) < 6 ?
                                              cCompSelTable[comp_sel_r] :
                                              agl::TextureCompSel::cTextureCompSel_R;
    const s32 comp_sel_g = mCompSelG.ref();
    const agl::TextureCompSel comp_sel1 = static_cast<u32>(comp_sel_g) < 6 ?
                                              cCompSelTable[comp_sel_g] :
                                              agl::TextureCompSel::cTextureCompSel_G;
    const s32 comp_sel_b = mCompSelB.ref();
    const agl::TextureCompSel comp_sel2 = static_cast<u32>(comp_sel_b) < 6 ?
                                              cCompSelTable[comp_sel_b] :
                                              agl::TextureCompSel::cTextureCompSel_B;
    const s32 comp_sel_a = mCompSelA.ref();
    const agl::TextureCompSel comp_sel3 = static_cast<u32>(comp_sel_a) < 6 ?
                                              cCompSelTable[comp_sel_a] :
                                              agl::TextureCompSel::cTextureCompSel_A;

    context->mFormat = format_value;
    context->mSampler.setCompSel(comp_sel0, comp_sel1, comp_sel2, comp_sel3);
    context->mCompSelChanged = true;
}

void ChangeFormat::doCalcResultInfo_(MultiFilterResultInfo* result_info) const {
    static const agl::TextureFormat cFormatTable[] = {
        agl::TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,
        agl::TextureFormat::cTextureFormat_R5_G6_B5_uNorm,
        agl::TextureFormat::cTextureFormat_R8_G8_uNorm,
        agl::TextureFormat::cTextureFormat_R8_uNorm,
        agl::TextureFormat::cTextureFormat_R11_G11_B10_float,
    };

    const s32 format = mFormat.ref();
    if (static_cast<u32>(format) < 5)
        result_info->mFormat = cFormatTable[format];
}

void ChangeFormat::doResetParameters_() {
    mFormat = 4;
    mCompSelR = 0;
    mCompSelG = 1;
    mCompSelB = 2;
    mCompSelA = 3;
}

void ChangeFormat::doGenMessage_(sead::hostio::Context*) {}

ColorDrift::ColorDrift(int index)
    : MultiFilterUnit(FilterType::cFilterType_ColorDrift, index),
      mDriftR(sead::Vector2f::zero, "drift_r", "ずれR", &mParamObj),
      mDriftG(sead::Vector2f::zero, "drift_g", "ずれG", &mParamObj),
      mDriftB(sead::Vector2f::zero, "drift_b", "ずれB", &mParamObj) {}

ColorDrift::~ColorDrift() {}

void ColorDrift::doResetParameters_() {
    mDriftR = sead::Vector2f::zero;
    mDriftG = sead::Vector2f::zero;
    mDriftB = sead::Vector2f::zero;
}

// NON_MATCHING: instruction scheduling and register allocation only; the same source texture is
// selected, the same output size is clamped and the same dynamic texture, render target, render
// buffer and sampler are set up before the color drift draw. The instance pointer and the current
// core id are loaded in a different order and the source texture is selected with a branch instead
// of a conditional select, which does not affect the behaviour.
void ColorDrift::doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const {
    agl::TextureData* prev_texture = context->mResultTexture;
    agl::TextureData* src_texture = prev_texture != nullptr ? prev_texture : context->mSrcTexture;

    const s32 width = sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
    const s32 height = sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight());

    agl::TextureData* texture =
        context->mTextureCache.alloc(draw_context, "MultiFilterColorDrift", context->mFormat, width,
                                     height, 1, nullptr, DynamicTextureCache::AllocateType(), true);
    context->mResultTexture = texture;

    context->mRenderTargetColor.applyTextureData(*texture);

    const sead::Vector2f size(static_cast<f32>(width), static_cast<f32>(height));
    context->mRenderBuffer.setVirtualSize(size);
    context->mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f::zero, size));
    context->mSampler.applyTextureData(*src_texture);

    const s32 core_id = sead::CoreInfo::getCurrentCoreId();
    if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed()) {
        context->mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(context->mRenderBuffer);
        viewport.apply(draw_context, context->mRenderBuffer);

        ImageFilter2D::drawColorDrift(draw_context, context->mSampler, viewport, mDriftR.ref(),
                                      mDriftG.ref(), mDriftB.ref(), sead::Vector2f::ones,
                                      sead::Vector2f::zero);

        context->mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (prev_texture != nullptr)
        context->mTextureCache.free(prev_texture);

    if (context->mCompSelChanged) {
        context->mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, context->mAlphaCompSel);
        context->mCompSelChanged = false;
    }
}

void ColorDrift::doGenMessage_(sead::hostio::Context* context) {
    mDriftR.genMessageParameter(context, "Min=-10, Max=10");
    mDriftG.genMessageParameter(context, "Min=-10, Max=10");
    mDriftB.genMessageParameter(context, "Min=-10, Max=10");
}

Trimming::Trimming(int index)
    : MultiFilterUnit(FilterType::cFilterType_Trimming, index),
      mTrimCenter(sead::Vector2f::zero, "trim_center", "中心位置", &mParamObj),
      mTrimScale(sead::Vector2f(0.5f, 0.5f), "trim_scale", "スケール", &mParamObj) {}

Trimming::~Trimming() {}

void Trimming::doResetParameters_() {
    mTrimCenter = sead::Vector2f::zero;
    mTrimScale = sead::Vector2f(0.5f, 0.5f);
}

// NON_MATCHING: instruction scheduling, register allocation and stack frame layout only; the same
// source texture is selected, the same scaled output size is clamped and the same dynamic texture,
// render target, render buffer and sampler are set up before the texcoord draw. The overflow flag
// is read with a narrower load because only its low bit is tested.
void Trimming::doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const {
    agl::TextureData* prev_texture = context->mResultTexture;
    agl::TextureData* src_texture = prev_texture != nullptr ? prev_texture : context->mSrcTexture;

    const u32 src_width = sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
    const u32 src_height = sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight());
    const s32 width =
        sead::Mathi::max(1, static_cast<s32>(mTrimScale.ref().x * static_cast<f32>(src_width)));
    const s32 height =
        sead::Mathi::max(1, static_cast<s32>(mTrimScale.ref().y * static_cast<f32>(src_height)));

    agl::TextureData* texture = context->mTextureCache.alloc(
        draw_context, "MultiFilterTrimming", context->mFormat, static_cast<u32>(width),
        static_cast<u32>(height), 1, nullptr, DynamicTextureCache::AllocateType(), true);
    context->mResultTexture = texture;

    context->mRenderTargetColor.applyTextureData(*texture);

    const sead::Vector2f size(static_cast<f32>(width), static_cast<f32>(height));
    context->mRenderBuffer.setVirtualSize(size);
    context->mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f::zero, size));
    context->mSampler.applyTextureData(*src_texture);

    const s32 core_id = sead::CoreInfo::getCurrentCoreId();
    if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed()) {
        context->mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(context->mRenderBuffer);
        viewport.apply(draw_context, context->mRenderBuffer);

        ImageFilter2D::drawTextureTexCoord(
            draw_context, context->mSampler, viewport, sead::Vector2f::ones, 0.0f,
            sead::Vector2f(-mTrimCenter.ref().x, -mTrimCenter.ref().y), sead::Vector2f::ones,
            sead::Vector2f::zero);

        context->mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (prev_texture != nullptr)
        context->mTextureCache.free(prev_texture);

    if (context->mCompSelChanged) {
        context->mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, context->mAlphaCompSel);
        context->mCompSelChanged = false;
    }
}

// NON_MATCHING: register allocation only; the same scaled and clamped result size is written.
void Trimming::doCalcResultInfo_(MultiFilterResultInfo* result_info) const {
    result_info->mWidth =
        sead::Mathi::max(1, static_cast<s32>(mTrimScale.ref().x * result_info->mWidth));
    result_info->mHeight =
        sead::Mathi::max(1, static_cast<s32>(mTrimScale.ref().y * result_info->mHeight));
}

void Trimming::doGenMessage_(sead::hostio::Context* context) {
    mTrimCenter.genMessageParameter(context, "Min=-1.0, Max=1.0");
    mTrimScale.genMessageParameter(context, "Min=0.0, Max=1.0");
}

ReduceFilter::~ReduceFilter() {}

void ReduceFilter::doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const {
    // reduce_scale is the total reduction exponent. A scale of three or four is split into a
    // first pass, which reduces by two or four, and the trailing pass, which always reduces by
    // four.
    const s32 reduce_scale = mReduceScale.ref();
    FilterScale scale = static_cast<FilterScale>(reduce_scale);
    if (reduce_scale == 3)
        scale = FilterScale::cFilterScale_1;
    else if (reduce_scale == 4)
        scale = FilterScale::cFilterScale_2;
    else {
        drawReduce_(draw_context, context, scale);
        return;
    }
    drawReduce_(draw_context, context, scale);
    drawReduce_(draw_context, context, FilterScale::cFilterScale_2);
}

// NON_MATCHING: only the assignment of the callee-saved registers, the instruction scheduling and
// the stack frame layout differ; the same source texture is selected, the same clamped output
// size is computed, the same dynamic texture, render target, render buffer and sampler are set up,
// the same shader program variation is activated, the same three uniforms are set behind the same
// validity check and the same attribute and index stream are drawn, before the previous result
// texture is released and the component selection is updated. The source texture is picked with a
// branch instead of a conditional select and the previous result texture is spilled while the
// render target color stays in a register, which makes the frame slightly larger.
void ReduceFilter::drawReduce_(agl::DrawContext* draw_context, MultiFilterDrawContext* context,
                               FilterScale scale) const {
    agl::TextureData* prev_texture = context->mResultTexture;
    agl::TextureData* src_texture = prev_texture != nullptr ? prev_texture : context->mSrcTexture;

    // Reducing shrinks the texture the chain currently holds by the power of two given by the
    // scale, but the result never gets smaller than a single texel.
    const s32 width = sead::Mathi::max(
        1, static_cast<s32>(sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u) >>
                            static_cast<s32>(scale)));
    const s32 height = sead::Mathi::max(
        1, sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight()) >>
               static_cast<s32>(scale));

    agl::TextureData* texture =
        context->mTextureCache.alloc(draw_context, "MultiFilterReduce", context->mFormat, width,
                                     height, 1, nullptr, DynamicTextureCache::AllocateType(), true);
    context->mResultTexture = texture;

    context->mRenderTargetColor.applyTextureData(*texture);

    const sead::Vector2f size(static_cast<f32>(width), static_cast<f32>(height));
    context->mRenderBuffer.setVirtualSize(size);
    context->mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f::zero, size));
    context->mSampler.applyTextureData(*src_texture);

    const s32 core_id = sead::CoreInfo::getCurrentCoreId();
    if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed()) {
        context->mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(context->mRenderBuffer);
        viewport.apply(draw_context, context->mRenderBuffer);

        ShaderProgram* program = detail::ShaderHolder::instance()
                                     ->getShaderProgram(cReduceProgramIndex)
                                     ->getVariation(static_cast<s32>(scale));
        program->activate(draw_context, true);

        const f32 offset_adjust = mOffsetAdjust.ref();
        UniformLocation* uniform = program->getUniform(2);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &offset_adjust);

        // The shader is given the reciprocal of the sampled texture's width in both components.
        const u32 src_texture_width =
            sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
        const sead::Vector2f texel_size(1.0f / static_cast<f32>(src_texture_width),
                                        1.0f / static_cast<f32>(src_texture_width));
        uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &texel_size);

        // The remaining parameter pairs a zero offset with a unit scale.
        const sead::Vector4f uv_transform(0.0f, 0.0f, 1.0f, 1.0f);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &uv_transform);

        program->validate_();
        context->mSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
        drawIndexStream(draw_context, PrimitiveShape::instance()->getQuadIdxStream(
                                          PrimitiveShape::DrawType::Solid));
        context->mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (prev_texture != nullptr)
        context->mTextureCache.free(prev_texture);

    if (context->mCompSelChanged) {
        context->mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, context->mAlphaCompSel);
        context->mCompSelChanged = false;
    }
}

void ReduceFilter::doCalcResultInfo_(MultiFilterResultInfo* result_info) const {
    result_info->mWidth = sead::Mathi::max(1, result_info->mWidth >> mReduceScale.ref());
    result_info->mHeight = sead::Mathi::max(1, result_info->mHeight >> mReduceScale.ref());
}

void ReduceFilter::doResetParameters_() {
    mReduceScale = 2;
    mOffsetAdjust = 0.0f;
}

void ReduceFilter::doGenMessage_(sead::hostio::Context* context) {
    mOffsetAdjust.genMessageParameter(context, "Min=-10, Max=10");
}

ExpandFilter::~ExpandFilter() {}

void ExpandFilter::doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const {
    for (s32 i = mReduceScale.ref(); i > 0; --i)
        drawExpand_(draw_context, context, FilterScale::cFilterScale_1);
}

// NON_MATCHING: only the stack frame layout and the assignment of the callee-saved registers
// differ; the same source texture is selected, the same clamped output size is computed, the same
// dynamic texture, render target, render buffer and sampler are set up, the same shader program
// variation is activated, the same three uniforms are set behind the same validity check and the
// same attribute and index stream are drawn, before the previous result texture is released and
// the component selection is updated. The previous result texture stays in a register while the
// dynamic texture allocator instance is spilled instead, which makes the frame slightly larger.
void ExpandFilter::drawExpand_(agl::DrawContext* draw_context, MultiFilterDrawContext* context,
                               FilterScale scale) const {
    agl::TextureData* prev_texture = context->mResultTexture;
    agl::TextureData* src_texture = prev_texture != nullptr ? prev_texture : context->mSrcTexture;

    // Expanding doubles the size of the texture the chain currently holds per scale unit, but the
    // result is clamped to the size of the texture the chain started from.
    const s32 width = sead::Mathi::min(
        static_cast<s32>(sead::Mathu::max(static_cast<u32>(context->mSrcTexture->getWidth()), 1u)),
        static_cast<s32>(sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u)
                         << static_cast<s32>(scale)));
    const s32 height = sead::Mathi::min(
        sead::Mathi::max(context->mSrcTexture->getMinHeight_(), context->mSrcTexture->getHeight()),
        sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight())
            << static_cast<s32>(scale));

    agl::TextureData* texture =
        context->mTextureCache.alloc(draw_context, "MultiFilterExpand", context->mFormat, width,
                                     height, 1, nullptr, DynamicTextureCache::AllocateType(), true);
    context->mResultTexture = texture;

    context->mRenderTargetColor.applyTextureData(*texture);

    const sead::Vector2f size(static_cast<f32>(width), static_cast<f32>(height));
    context->mRenderBuffer.setVirtualSize(size);
    context->mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f::zero, size));
    context->mSampler.applyTextureData(*src_texture);

    const s32 core_id = sead::CoreInfo::getCurrentCoreId();
    if (!DynamicTextureAllocator::instance()->getContext(core_id).isOverflowed()) {
        context->mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(context->mRenderBuffer);
        viewport.apply(draw_context, context->mRenderBuffer);

        ShaderProgram* program = detail::ShaderHolder::instance()
                                     ->getShaderProgram(cExpandProgramIndex)
                                     ->getVariation(static_cast<s32>(scale));
        program->activate(draw_context, true);

        const f32 offset_adjust = mOffsetAdjust.ref();
        UniformLocation* uniform = program->getUniform(2);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &offset_adjust);

        // The shader is given the reciprocal of the sampled texture's width in both components.
        const u32 src_texture_width =
            sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
        const sead::Vector2f texel_size(1.0f / static_cast<f32>(src_texture_width),
                                        1.0f / static_cast<f32>(src_texture_width));
        uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &texel_size);

        // The remaining parameter pairs a zero offset with a unit scale.
        const sead::Vector4f uv_transform(0.0f, 0.0f, 1.0f, 1.0f);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &uv_transform);

        program->validate_();
        context->mSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
        drawIndexStream(draw_context, PrimitiveShape::instance()->getQuadIdxStream(
                                          PrimitiveShape::DrawType::Solid));
        context->mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (prev_texture != nullptr)
        context->mTextureCache.free(prev_texture);

    if (context->mCompSelChanged) {
        context->mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, context->mAlphaCompSel);
        context->mCompSelChanged = false;
    }
}

void ExpandFilter::doCalcResultInfo_(MultiFilterResultInfo* result_info) const {
    result_info->mWidth =
        sead::Mathi::min(result_info->mMaxWidth, result_info->mWidth << mReduceScale.ref());
    result_info->mHeight =
        sead::Mathi::min(result_info->mMaxHeight, result_info->mHeight << mReduceScale.ref());
}

void ExpandFilter::doResetParameters_() {
    mReduceScale = 2;
    mOffsetAdjust = 0.0f;
}

void ExpandFilter::doGenMessage_(sead::hostio::Context* context) {
    mOffsetAdjust.genMessageParameter(context, "Min=-10, Max=10");
}

}  // namespace agl::utl
