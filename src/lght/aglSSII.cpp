#include "KingSystem/Graphics/aglSSII.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::lght {

namespace {

/// The indices of the shader programs the SSII passes draw with.
constexpr s32 cReprojectionProgramIndex = 121;
constexpr s32 cRefProgramIndex = 122;
constexpr s32 cReduceProgramIndex = 123;
constexpr s32 cReduceWithPreRenderProgramIndex = 124;
constexpr s32 cPreRenderProgramIndex = 125;
constexpr s32 cExpandProgramIndex = 126;
constexpr s32 cAntiHowlingProgramIndex = 127;

/// The number of reduction levels a render setting holds.
constexpr s32 cMaxReduceLevelNum = 10;

/// Maps the level of the effect to the level the model light buffer is stored at. The values come
/// from the quality table of the effect.
const s32 cModelLightLevelTable[16] = {4, 3, 2, 1, 0, 0, 0, 1, 2, 3, 5, 6, 7, 8, 0, 0};

/// The reduction level every element of a render setting is assigned; one row is picked by the
/// quality setting.
const s32 cReduceSettingTable[8][cMaxReduceLevelNum] = {
    {0, 0, 1, 1, 1, 1, 1, 1, 2, 2}, {0, 1, 1, 1, 1, 1, 2, 2, 2, 2}, {1, 1, 1, 1, 2, 2, 2, 2, 2, 2},
    {1, 1, 2, 2, 2, 2, 2, 2, 2, 2}, {2, 2, 2, 2, 2, 2, 2, 2, 2, 2}, {3, 7, 6, 2, 1, 5, 4, 0, 0, 4},
    {7, 3, 2, 6, 5, 1, 7, 4, 5, 6}, {2, 1, 0, 3, 0, 1, 5, 3, 7, 6},
};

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

SSII::~SSII() = default;

// NON_MATCHING: identical logic; only the comparisons of the reduction loop index with the model
// light level are emitted as a wider integer and with their operands swapped.
void SSII::applyQualitySetting_() {
    mModelLightLevel = cModelLightLevelTable[mModelLightLevelIndex];

    for (s32 i = 0; i < cMaxReduceLevelNum; ++i) {
        mRedBufRenderSettings[i].mLevel = cReduceSettingTable[mReduceSettingIndex][i];
        mRedBufRenderSettings[i].mLevelSub = cReduceSettingTable[mReduceSettingIndex][i];
    }

    for (s32 i = 0; i < cMaxReduceLevelNum; ++i) {
        mRedBufRenderSettings[i].mMacroValue0 = 2;
        mRedBufRenderSettings[i].mMacroValue1 = 0;
        mRedBufRenderSettings[i].mScale = 1.0f;
    }

    for (s32 i = 0; i < cMaxReduceLevelNum; ++i) {
        s32 macro_value = 2;
        if (i != mModelLightLevel + 1)
            macro_value = 3;
        if (i == mModelLightLevel)
            macro_value = 1;
        mRedBufRenderSettings[i].mMacroValue2 = macro_value;
        mRedBufRenderSettings[i].mEnable = 1;
        mRedBufRenderSettings[i].mWeight = 1.0f;
    }

    mReduceLevelNum = mBaseLevelNum - cModelLightLevelTable[mReduceLevelIndex];
    mRefLevelNum = mBaseLevelNum - cModelLightLevelTable[mRefLevelIndex];
    if (mReduceLevelNum < 1)
        mReduceLevelNum = 1;
    if (mRefLevelNum < 1)
        mRefLevelNum = 1;
    const s32 level_delta = mReduceLevelNum - mLevelOffset;
    mLevelNumDelta = level_delta > 0 ? level_delta : 0;
}

// NON_MATCHING: identical logic; only the order in which the frustum values are loaded and
// multiplied, and the floating point registers the products are kept in, differ.
void SSII::calcView(s32 view_index, const cull::ViewFrustumCulling& view_frustum) {
    if ((mFlags & Flag_Initialized) == 0)
        return;

    Context& context = mContexts[view_index];
    context.mViewFrustumCulling = view_frustum;

    const f32 aspect = view_frustum.mAspect;
    const f32 tan_half_fovy = view_frustum.mTanHalfFovy;
    context.mProjectionScale.x = aspect * tan_half_fovy;
    context.mProjectionScale.y = tan_half_fovy;

    const f32 offset_x = view_frustum.mOffset.x * 2.0f;
    const f32 offset_y = view_frustum.mOffset.y * 2.0f;
    context.mProjectionOffset.x = offset_x * aspect * tan_half_fovy;
    context.mProjectionOffset.y = tan_half_fovy * offset_y;

    if (mLevelNumRequested == mBaseLevelNum)
        return;
    mBaseLevelNum = mLevelNumRequested;
    applyQualitySetting_();
}

void SSII::calcGPU() {}

void SSII::calcViewGPU(s32 view_index) {
    (void)view_index;
}

void SSII::draw(agl::DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                const sead::Viewport& viewport, const agl::TextureData& texture_data0,
                const agl::TextureData& texture_data1, const agl::TextureData& texture_data2,
                const agl::TextureData& texture_data3) const {
    draw_(draw_context, view_index, &render_buffer, nullptr, viewport, &texture_data0, nullptr,
          &texture_data1, &texture_data2, &texture_data3);
}

void SSII::draw(agl::DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                const RenderBuffer& render_buffer2, const sead::Viewport& viewport,
                const agl::TextureData& texture_data0, const agl::TextureData& texture_data1,
                const agl::TextureData& texture_data2,
                const agl::TextureData& texture_data3) const {
    draw_(draw_context, view_index, &render_buffer, &render_buffer2, viewport, &texture_data0,
          nullptr, &texture_data1, &texture_data2, &texture_data3);
}

void SSII::draw(agl::DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                const sead::Viewport& viewport, const agl::TextureData& texture_data0,
                const agl::TextureData& texture_data1) const {
    draw_(draw_context, view_index, &render_buffer, nullptr, viewport, nullptr, nullptr, nullptr,
          &texture_data0, &texture_data1);
}

void SSII::draw(agl::DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                const RenderBuffer& render_buffer2, const sead::Viewport& viewport,
                const agl::TextureData& texture_data0,
                const agl::TextureData& texture_data1) const {
    draw_(draw_context, view_index, &render_buffer, &render_buffer2, viewport, nullptr, nullptr,
          nullptr, &texture_data0, &texture_data1);
}

// NON_MATCHING: identical logic; only register allocation and the stack frame layout differ.
bool SSII::allocReprojectionBuffer_(agl::DrawContext* draw_context, s32 view_index) const {
    const Context& context = mContexts[view_index];
    TexBuf& tex_buf = context.mReprojectionTexBuf;

    if ((mFlags & Flag_UseReprojection) == 0) {
        tex_buf.release();
        return false;
    }

    if (tex_buf.mIsAllocated) {
        if (tex_buf.mWidth == context.mReprojectionWidth &&
            tex_buf.mHeight == context.mReprojectionHeight)
            return false;
        tex_buf.release();
    }

    TextureData* texture = utl::DynamicTextureAllocator::instance()->allocWithoutContext(
        draw_context, sead::SafeString("PrevFrameBuffer"),
        TextureFormat::cTextureFormat_R11_G11_B10_float, context.mReprojectionWidth,
        context.mReprojectionHeight, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    tex_buf.init(draw_context, texture, context.mReprojectionWidth, context.mReprojectionHeight);
    tex_buf.mIsAllocated = true;
    tex_buf.mIsUsed = true;

    tex_buf.mRenderBuffer.bind(draw_context);
    tex_buf.mRenderBuffer.clear(draw_context, 0, sead::FrameBuffer::cColor, sead::Color4f::cBlack,
                                1.0f, 0);
    return true;
}

// NON_MATCHING: identical logic; only register allocation, instruction scheduling and the order of
// the basic blocks differ, so the two reduce passes are laid out differently while computing the
// same program variations, uniforms and draws.
void SSII::drawReduce_(agl::DrawContext* draw_context, s32 view_index, s32 level,
                       const RenderBuffer& render_buffer, const TextureSampler& texture_sampler,
                       bool is_first) const {
    (void)view_index;

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    const TextureData& texture_data = texture_sampler.getTextureData();
    u32 width = texture_data.getWidth();
    if (width <= 1)
        width = 1;
    const s32 min_height = texture_data.getMinHeight_();
    u32 height = texture_data.getHeight();
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(width),
                                    1.0f / static_cast<f32>(height));

    if (level < 1 || (mFlags & Flag_ReduceWithPreRender) == 0) {
        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(cReduceProgramIndex);
        s32 variation = program->getVariationMacros()[0].mVariationNum * level;
        if (is_first)
            variation += program->getVariationMacros()[1].mVariationNum;
        program = program->getVariation(variation);
        program->activate(draw_context, true);
        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &texel_size);
        texture_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
        render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    } else {
        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(cReduceWithPreRenderProgramIndex);
        s32 variation = program->getVariationMacros()[1].mVariationNum * level;
        program = program->getVariation(variation);
        program->activate(draw_context, true);
        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &texel_size);
        texture_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
        render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

        variation = program->getVariationMacros()[1].mVariationNum * level +
                    program->getVariationMacros()[0].mVariationNum;
        program = program->getVariation(variation);
        program->activate(draw_context, true);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &texel_size);
        {
            TextureSampler color_sampler(*render_buffer.getRenderTargetColor(0));
            color_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        }
        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
        render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    }
}

void SSII::drawReduceWithPreRender_(agl::DrawContext* draw_context, s32 view_index, s32 level,
                                    const RenderBuffer& render_buffer,
                                    const TextureSampler& texture_sampler0,
                                    const TextureSampler& texture_sampler1) const {
    (void)view_index;

    const RenderTargetColor* color_target = render_buffer.getRenderTargetColor(0);
    u32 width = color_target->getWidth();
    if (width <= 1)
        width = 1;
    const s32 min_height = color_target->getMinHeight_();
    u32 height = color_target->getHeight();
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    TexBuf tex_buf;
    tex_buf.init(draw_context,
                 utl::DynamicTextureAllocator::instance()->alloc(
                     draw_context, sead::SafeString("temp_pre_render_buf"),
                     TextureFormat::cTextureFormat_R11_G11_B10_float, width, height, 1, nullptr,
                     static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false),
                 width, height);
    tex_buf.mIsAllocated = true;
    tex_buf.mIsUsed = false;

    tex_buf.mRenderBuffer.bind(draw_context);
    {
        sead::Viewport viewport(tex_buf.mRenderBuffer);
        viewport.apply(draw_context, tex_buf.mRenderBuffer);
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cPreRenderProgramIndex);
    program->activate(draw_context, true);
    texture_sampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
    texture_sampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    tex_buf.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

    drawReduce_(draw_context, view_index, level, render_buffer, tex_buf.mTextureSampler, false);

    tex_buf.release();
}

// NON_MATCHING: identical logic; only register allocation and instruction scheduling differ.
void SSII::drawSSII_(agl::DrawContext* draw_context, s32 view_index,
                     const RedBufRenderSetting& setting, const RenderBuffer& render_buffer,
                     const sead::Viewport& viewport, const ReduceBuffer& reduce_buffer0,
                     const ReduceBuffer& reduce_buffer1, bool is_first) const {
    const Context& context = mContexts[view_index];

    render_buffer.bind(draw_context);
    viewport.apply(draw_context, render_buffer);

    const TextureData& texture_data = *reduce_buffer0[1].mTextureData;
    u32 width = texture_data.getWidth();
    if (width <= 1)
        width = 1;
    const s32 min_height = texture_data.getMinHeight_();
    u32 height = texture_data.getHeight();
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cReprojectionProgramIndex);
    s32 variation = is_first ? program->getVariationMacros()[0].mVariationNum : 0;
    variation += program->getVariationMacros()[1].mVariationNum * setting.mMacroValue0;
    variation += program->getVariationMacros()[2].mVariationNum * setting.mMacroValue1;
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &context.mProjectionScale);
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &context.mProjectionOffset);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(width),
                                    1.0f / static_cast<f32>(height));
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    const sead::Vector2f viewport_texel_size(1.0f / viewport.getSizeX(),
                                             1.0f / viewport.getSizeY());
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &viewport_texel_size);

    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &setting.mScale);

    const f32 depth_range =
        context.mViewFrustumCulling.mFarDistance - context.mViewFrustumCulling.mNearDistance;
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &depth_range);

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &context.mViewFrustumCulling.mNearDistance);

    uniform = program->getUniform(7);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &mIntensity);

    reduce_buffer0[1].mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1,
                                               false);
    reduce_buffer0[0].mTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1,
                                               false);
    reduce_buffer0[2].mTextureSampler.activate(draw_context, program->getSamplerLocation(3), -1,
                                               false);
    reduce_buffer0[3].mTextureSampler.activate(draw_context, program->getSamplerLocation(2), -1,
                                               false);
    reduce_buffer1[0].mTextureSampler.activate(draw_context, program->getSamplerLocation(5), -1,
                                               false);
    reduce_buffer1[2].mTextureSampler.activate(draw_context, program->getSamplerLocation(7), -1,
                                               false);
    reduce_buffer1[3].mTextureSampler.activate(draw_context, program->getSamplerLocation(6), -1,
                                               false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; only the choice of registers, the stack slot each temporary
// lives in, the instruction order, and whether the conversions of the texture size are done once
// or at each use differ.
void SSII::drawRef_(agl::DrawContext* draw_context, s32 view_index, f32 weight, s32 macro_value0,
                    s32 macro_value1, const RenderBuffer& render_buffer,
                    const sead::Viewport& viewport, const ReduceBuffer& reduce_buffer0,
                    const ReduceBuffer& reduce_buffer1, const ReduceBuffer& reduce_buffer2) const {
    const Context& context = mContexts[view_index];

    render_buffer.bind(draw_context);
    viewport.apply(draw_context, render_buffer);

    const TextureData& texture_data = *reduce_buffer0[1].mTextureData;
    u32 width = texture_data.getWidth();
    if (width <= 1)
        width = 1;
    const s32 min_height = texture_data.getMinHeight_();
    u32 height = texture_data.getHeight();
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    const f32 viewport_size_x = viewport.getSizeX();
    const f32 viewport_size_y = viewport.getSizeY();

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cRefProgramIndex);
    s32 variation = program->getVariationMacros()[0].mVariationNum * macro_value0;
    variation += program->getVariationMacros()[1].mVariationNum * macro_value1;
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &context.mProjectionScale);
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &context.mProjectionOffset);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(width),
                                    1.0f / static_cast<f32>(height));
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    const sead::Vector2f viewport_texel_size(1.0f / viewport_size_x, 1.0f / viewport_size_y);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &viewport_texel_size);

    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &weight);

    const f32 depth_range =
        context.mViewFrustumCulling.mFarDistance - context.mViewFrustumCulling.mNearDistance;
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &depth_range);

    uniform = program->getUniform(6);
    const f32 near_distance = context.mViewFrustumCulling.mNearDistance;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &near_distance);

    uniform = program->getUniform(7);
    const f32 intensity = mIntensity;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &intensity);
    uniform = program->getUniform(8);
    const f32 ref_value0 = mRefValue0;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &ref_value0);
    uniform = program->getUniform(9);
    const f32 ref_value1 = mRefValue1;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &ref_value1);

    reduce_buffer0[1].mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1,
                                               false);
    reduce_buffer1[0].mTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1,
                                               false);
    reduce_buffer1[2].mTextureSampler.activate(draw_context, program->getSamplerLocation(3), -1,
                                               false);
    reduce_buffer1[3].mTextureSampler.activate(draw_context, program->getSamplerLocation(2), -1,
                                               false);
    reduce_buffer2[0].mTextureSampler.activate(draw_context, program->getSamplerLocation(5), -1,
                                               false);
    reduce_buffer2[2].mTextureSampler.activate(draw_context, program->getSamplerLocation(7), -1,
                                               false);
    reduce_buffer2[3].mTextureSampler.activate(draw_context, program->getSamplerLocation(6), -1,
                                               false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

void SSII::drawAntiHowling_(agl::DrawContext* draw_context, s32 view_index,
                            const RenderBuffer& render_buffer,
                            const TextureSampler& texture_sampler0,
                            const TextureSampler& texture_sampler1) const {
    (void)view_index;

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cAntiHowlingProgramIndex);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    const f32 strength = mAntiHowlingStrength;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &strength);

    texture_sampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
    texture_sampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; only the choice of registers, the stack slot each temporary
// lives in, the instruction order and the branch the flag test of the third macro value is
// emitted as differ.
void SSII::drawExpand_(agl::DrawContext* draw_context, s32 view_index,
                       const RenderBuffer& render_buffer, const TextureSampler& texture_sampler0,
                       const TextureSampler& texture_sampler1,
                       const TextureSampler& texture_sampler2,
                       const TextureSampler& texture_sampler3,
                       const TextureSampler& texture_sampler4,
                       const TextureSampler* texture_sampler5,
                       const TextureSampler* texture_sampler6, s32 level, bool is_first) const {
    const Context& context = mContexts[view_index];

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    const TextureData& texture_data = texture_sampler0.getTextureData();
    u32 width = texture_data.getWidth();
    if (width <= 1)
        width = 1;
    const s32 min_height = texture_data.getMinHeight_();
    u32 height = texture_data.getHeight();
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    const RenderTargetColor* color_target = render_buffer.getRenderTargetColor(0);
    u32 target_width = color_target->getWidth();
    if (target_width <= 1)
        target_width = 1;
    const s32 target_min_height = color_target->getMinHeight_();
    u32 target_height = color_target->getHeight();
    if (target_min_height > static_cast<s32>(target_height))
        target_height = static_cast<u32>(target_min_height);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cExpandProgramIndex);
    s32 variation = 0;
    if (texture_sampler6 != nullptr)
        variation += program->getVariationMacros()[0].mVariationNum;
    variation += program->getVariationMacros()[1].mVariationNum * level;
    variation += (mFlags & Flag_ReduceWithPreRender) != 0 ?
                     program->getVariationMacros()[2].mVariationNum :
                     0;
    if (texture_sampler5 != nullptr || is_first)
        variation += program->getVariationMacros()[3].mVariationNum * (is_first ? 2 : 1);
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &context.mProjectionScale);
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &context.mProjectionOffset);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(width),
                                    1.0f / static_cast<f32>(height));
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    const sead::Vector2f target_texel_size(1.0f / static_cast<f32>(target_width),
                                           1.0f / static_cast<f32>(target_height));
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &target_texel_size);

    const f32 depth_range =
        context.mViewFrustumCulling.mFarDistance - context.mViewFrustumCulling.mNearDistance;
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &depth_range);

    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &context.mViewFrustumCulling.mNearDistance);

    texture_sampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
    texture_sampler1.activate(draw_context, program->getSamplerLocation(2), -1, false);
    texture_sampler2.activate(draw_context, program->getSamplerLocation(3), -1, false);
    texture_sampler3.activate(draw_context, program->getSamplerLocation(5), -1, false);
    texture_sampler4.activate(draw_context, program->getSamplerLocation(6), -1, false);
    if (texture_sampler6 != nullptr)
        texture_sampler6->activate(draw_context, program->getSamplerLocation(1), -1, false);
    if (texture_sampler5 != nullptr)
        texture_sampler5->activate(draw_context, program->getSamplerLocation(4), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    if (texture_sampler6 != nullptr && texture_sampler5 == nullptr)
        render_buffer.getRenderTargetColor(1)->invalidateGPUCache(draw_context);
}

void SSII::setReprojectionBuffer(agl::DrawContext* draw_context, s32 view_index,
                                 const agl::TextureData& texture_data) const {
    if ((mFlags & (Flag_Initialized | Flag_UseReprojection)) !=
        (Flag_Initialized | Flag_UseReprojection))
        return;

    const Context& context = mContexts[view_index];
    const TexBuf& tex_buf = context.mReprojectionTexBuf;
    const f32 width = static_cast<f32>(tex_buf.mWidth);
    const f32 height = static_cast<f32>(tex_buf.mHeight);

    mGraphicsContexts[0].apply(draw_context);
    tex_buf.mRenderBuffer.bind(draw_context);
    tex_buf.mViewport.apply(draw_context, tex_buf.mRenderBuffer);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cReduceProgramIndex);
    program = program->getVariation(0);
    program->activate(draw_context, true);

    TextureSampler texture_sampler(texture_data);
    const sead::Vector2f texel_size(1.0f / width, 1.0f / height);
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);
    texture_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    tex_buf.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}
}  // namespace agl::lght
