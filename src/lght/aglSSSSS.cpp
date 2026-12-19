#include "KingSystem/Graphics/aglSSSSS.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadDrawContext.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglGraphicsContextFields.h"
#include "common/aglRenderTarget.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::lght {

namespace {

/// The level table of the reduction chain holds this many levels.
constexpr s32 cMaxReduceLevelNum = 10;
/// At most this many blur passes are drawn, one per level of the SSS colours.
constexpr s32 cBlurPassMax = 3;

/// The indices of the shader programs the SSS passes draw with.
constexpr s32 cBlurProgramIndex = 130;
constexpr s32 cReduceProgramIndex = 132;
constexpr s32 cExpandSSSProgramIndex = 131;
constexpr s32 cWeightMergeProgramIndex = 134;
constexpr s32 cMergeProgramIndex = 133;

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

/// Sets up the blend state of a graphics context the SSS passes draw with. The factor and equation
/// numbers are the NVN blend enums, which sead::Graphics mirrors but does not expose by name.
void setUpBlendGraphicsContext(sead::GraphicsContext& context, u8 src_color, u8 src_alpha,
                               u8 dst_color, u8 dst_alpha, u8 color_equation, u8 alpha_equation) {
    context.setDepthTestEnable(false);
    context.setDepthWriteEnable(false);
    context.setBlendEnable(0, true);

    GraphicsContextFields::BlendTarget& target =
        reinterpret_cast<GraphicsContextFields*>(&context)->mBlendTargets[0];
    target.sourceColorFactor = static_cast<sead::Graphics::BlendFactor>(src_color);
    target.sourceAlphaFactor = static_cast<sead::Graphics::BlendFactor>(src_alpha);
    target.destinationColorFactor = static_cast<sead::Graphics::BlendFactor>(dst_color);
    target.destinationAlphaFactor = static_cast<sead::Graphics::BlendFactor>(dst_alpha);
    target.colorEquation = static_cast<sead::Graphics::BlendEquation>(color_equation);
    target.alphaEquation = static_cast<sead::Graphics::BlendEquation>(alpha_equation);
}

}  // namespace

// NON_MATCHING: identical logic; only the code generation differs.
//  - sead::GraphicsContext is four bytes longer in this tree than in the original (see the note on
//    SSSSS), so the graphics contexts after the first one, and every member the view state is read
//    from after them, sit further along in the object than in the original binary.
//  - the arguments the pass helpers do not read (the object and the view index of drawReduce_(),
//    drawExpandSSS_() and drawWeightMerge_(), and the weight of the last two) are still set up
//    here, because the bodies of those passes are not part of this translation unit yet; the
//    original's compiler drops them.
//  - the loops over the reduction levels are scheduled differently and keep their temporaries in
//    different places, which makes the function 16 bytes shorter than the original.
void SSSSS::draw(agl::DrawContext* draw_context, s32 view_index,
                 const sead::Viewport& viewport) const {
    if (!(mFlags & Flag_Initialized))
        return;

    Context& ctx = mContexts[view_index];
    ctx.mFlags |= Context::Flag_Built;

    // The reduction chain of the view has one level per colour and blur pass, one level for every
    // level a blur pass covers, and one level less than their sum because the last level of a pass
    // is the first level of the next one.
    s32 blur_pass_num = sead::Mathi::min(mBlurPassNum, cBlurPassMax);
    s32 level_num = mColorLevelNum + blur_pass_num + mBlurLevelNum - 1;
    s32 color_level_num = sead::Mathi::min(mColorLevelNum, level_num);

    if (level_num > 0) {
        u32 width = static_cast<u32>(viewport.getSizeX());
        u32 height = static_cast<u32>(viewport.getSizeY());
        u32 level_mask = 1;

        // The buffers of the reduction chain are allocated for the level sizes of the view, until
        // the view is too small to halve or the chain is longer than the level table.
        s32 i = 0;
        while (i < level_num) {
            if (i >= cMaxReduceLevelNum || height == 0 || width == 0)
                break;

            ctx.mBlurReduceTexBufs[i].mWidth = width;
            ctx.mBlurReduceTexBufs[i].mHeight = height;
            ctx.mBlurReduceTexBufs[i].mLevelMask = level_mask;

            width >>= 1;
            height >>= 1;
            level_mask <<= 1;
            ++i;
        }

        // The levels that could not be allocated are taken off the blur passes.
        if (color_level_num > i)
            color_level_num = i - 1;
        blur_pass_num = 1 - mBlurLevelNum - mColorLevelNum + i;
        level_num = i;
    }

    ctx.mLevelNum = level_num;
    ctx.mColorLevelNum = color_level_num;
    ctx.mBlurPassNum = blur_pass_num;

    // The model light buffer is rendered at the level of the base buffer of the chain.
    const s32 base_level = sead::Mathi::min(mModelLightLevel, color_level_num);
    ctx.mBaseLevel = base_level;

    const TexBuf& base_buffer = ctx.mBlurReduceTexBufs[base_level];
    const u32 base_width = base_buffer.mWidth;
    const u32 base_height = base_buffer.mHeight;

    ctx.mModelLightTexBuf.init(draw_context,
                               allocTexture_(draw_context, sead::SafeString("model_light_buf"),
                                             TextureFormat::cTextureFormat_R11_G11_B10_float,
                                             base_width, base_height));
    ctx.mModelLightTexBuf.mIsAllocated = true;
    ctx.mModelLightTexBuf.mIsUsed = false;

    ctx.mModelDepthTexBuf.init(draw_context,
                               allocTexture_(draw_context, sead::SafeString("model_depth_buf"),
                                             TextureFormat::cTextureFormat_Depth_16, base_width,
                                             base_height));
    ctx.mModelDepthTexBuf.mIsAllocated = true;
    ctx.mModelDepthTexBuf.mIsUsed = false;

    if (mFlags & Flag_SSSColor) {
        ctx.mModelSSSColorTexBuf.init(
            draw_context, allocTexture_(draw_context, sead::SafeString("model_sss_color_buf"),
                                        TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, base_width,
                                        base_height));
        ctx.mModelSSSColorTexBuf.mIsAllocated = true;
        ctx.mModelSSSColorTexBuf.mIsUsed = false;
    }

    // The model is rendered into the model light buffer, the model depth buffer and, while the SSS
    // colour is reduced, the model SSS colour buffer as well.
    const f32 base_width_f = static_cast<f32>(base_width);
    const f32 base_height_f = static_cast<f32>(base_height);
    RenderBuffer& render_buffer = ctx.mRenderBuffer;
    render_buffer.setRenderTargetColorNullAll();
    render_buffer.setRenderTargetColor(0, &ctx.mModelLightTexBuf.mRenderTargetColor);
    render_buffer.setVirtualSize(sead::Vector2f(base_width_f, base_height_f));
    render_buffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, base_width_f, base_height_f));
    render_buffer.setRenderTargetDepth(&ctx.mModelDepthTexBuf.mRenderTargetDepth);
    if (mFlags & Flag_SSSColor)
        render_buffer.setRenderTargetColor(1, &ctx.mModelSSSColorTexBuf.mRenderTargetColor);

    render_buffer.bind(draw_context);
    {
        sead::Viewport buffer_viewport(render_buffer);
        buffer_viewport.apply(draw_context, render_buffer);
    }
    render_buffer.clear(draw_context, sead::FrameBuffer::cColor | sead::FrameBuffer::cDepth,
                        sead::Color4f::cBlack, 1.0f, 0);
    if (mFlags & Flag_SSSColor)
        render_buffer.clear(draw_context, 1, sead::FrameBuffer::cColor, sead::Color4f::cBlack, 1.0f,
                            0);

    const CallbackArg callback_arg = {&ctx.mRenderBuffer, draw_context,
                                      (mFlags & Flag_SSSColor) != 0, view_index};
    if (mCallbackDelegate)
        mCallbackDelegate->invoke(callback_arg);

    ctx.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    ctx.mRenderBuffer.getRenderTargetDepth()->invalidateGPUCache(draw_context);
    if (mFlags & Flag_SSSColor)
        ctx.mRenderBuffer.getRenderTargetColor(1)->invalidateGPUCache(draw_context);

    // The reduced SSS buffer holds the model light reduced down to the level the SSS buffers are
    // merged at; the full difference pass reads it as well.
    if (mFlags & (Flag_ReducedSSS | Flag_FullDifSSS)) {
        const TexBuf& reduced_source = ctx.mBlurReduceTexBufs[base_level + 1];
        ctx.mReducedSSSTexBuf.init(draw_context,
                                   allocTexture_(draw_context, sead::SafeString("no_sss"),
                                                 TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                 reduced_source.mWidth, reduced_source.mHeight));
        ctx.mReducedSSSTexBuf.mIsAllocated = true;
        ctx.mReducedSSSTexBuf.mIsUsed = false;

        mGraphicsContexts[0].apply(draw_context);
        drawReduce_(draw_context, view_index, ctx.mReducedSSSTexBuf.mRenderBuffer,
                    ctx.mModelLightTexBuf.mTextureSampler, true, 1.0f);
    }

    // The reduction of the model light starts one level below the base level, but not above the
    // first level of the colour reduction.
    const s32 reduce_start =
        ctx.mBaseLevel < ctx.mColorLevelNum ? ctx.mBaseLevel + 1 : ctx.mColorLevelNum;

    mGraphicsContexts[0].apply(draw_context);
    for (s32 i = reduce_start; i < ctx.mColorLevelNum + ctx.mBlurPassNum; i++) {
        TexBuf& buffer = ctx.mBlurReduceTexBufs[i];
        buffer.init(draw_context, allocTexture_(draw_context, sead::SafeString("blur_reduce"),
                                                TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                buffer.mWidth, buffer.mHeight));
        buffer.mIsAllocated = true;
        buffer.mIsUsed = false;

        const TexBuf& source =
            i > reduce_start ? ctx.mBlurReduceTexBufs[i - 1] : ctx.mModelLightTexBuf;
        drawReduce_(draw_context, view_index, buffer.mRenderBuffer, source.mTextureSampler, true,
                    1.0f);

        sead::FormatFixedSafeString<64> name("BlurReduce%d", i);
    }

    // The model light buffer is only kept while it holds the result of the view.
    if (!(mFlags & Flag_UseModelLight))
        ctx.mModelLightTexBuf.release();

    // The colour reduction lowers the model SSS colour down to the level the SSS buffers are
    // merged at.
    if (mFlags & Flag_SSSColor) {
        const s32 color_end = ctx.mColorLevelNum + ctx.mBlurPassNum + mBlurLevelNum;

        mGraphicsContexts[0].apply(draw_context);
        for (s32 i = reduce_start; i < color_end - 1; i++) {
            TexBuf& buffer = ctx.mColorReduceTexBufs[i];
            buffer.init(draw_context, allocTexture_(draw_context, sead::SafeString("color_reduce"),
                                                    TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                    ctx.mBlurReduceTexBufs[i].mWidth,
                                                    ctx.mBlurReduceTexBufs[i].mHeight));
            buffer.mIsAllocated = true;
            buffer.mIsUsed = false;

            const TexBuf& source =
                i > reduce_start ? ctx.mColorReduceTexBufs[i - 1] : ctx.mModelSSSColorTexBuf;
            drawReduce_(draw_context, view_index, buffer.mRenderBuffer, source.mTextureSampler,
                        false, 1.0f);

            sead::FormatFixedSafeString<64> name("ColorReduce%d", i);
        }
    }

    // Every blur pass merges the levels it covers: the levels are reduced from the level below the
    // pass first, then merged back up into the level the pass starts at.
    for (s32 pass = 0; pass < ctx.mBlurPassNum; pass++) {
        const s32 level_base = ctx.mColorLevelNum + pass;

        for (s32 i = level_base + 1; i < level_base + mBlurLevelNum; i++) {
            TexBuf& temp = ctx.mTempReduceTexBufs[i];
            temp.init(draw_context, allocTexture_(draw_context, sead::SafeString("temp_reduce"),
                                                  TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                  ctx.mBlurReduceTexBufs[i].mWidth,
                                                  ctx.mBlurReduceTexBufs[i].mHeight));
            temp.mIsAllocated = true;
            temp.mIsUsed = false;

            const TexBuf& source =
                i > level_base + 1 ? ctx.mTempReduceTexBufs[i - 1] : ctx.mBlurReduceTexBufs[i - 1];
            drawReduce_(draw_context, view_index, temp.mRenderBuffer, source.mTextureSampler, false,
                        1.0f);
        }

        for (s32 i = 0; i < mBlurLevelNum; i++) {
            const s32 level_from_end = mBlurLevelNum - 1 - i;
            const s32 level = level_base + level_from_end;
            TexBuf& source =
                level_from_end == 0 ? ctx.mBlurReduceTexBufs[level] : ctx.mTempReduceTexBufs[level];

            if (mFlags & Flag_ExpandSSSColor) {
                TexBuf& lower = level_from_end == 1 ? ctx.mBlurReduceTexBufs[level - 1] :
                                                      ctx.mTempReduceTexBufs[level - 1];
                TexBuf& dst = level_from_end == 0 ? source : lower;

                const s32 color_index = sead::Mathi::min(level_from_end, 2);
                sead::Color4f color = mSSSColor[color_index];
                if (color_index == 0) {
                    color.r /= mSSSColor[0].r + mSSSColor[1].r + mSSSColor[2].r;
                    color.g /= mSSSColor[0].g + mSSSColor[1].g + mSSSColor[2].g;
                    color.b /= mSSSColor[0].b + mSSSColor[1].b + mSSSColor[2].b;
                } else {
                    const sead::Color4f& prev_color = mSSSColor[color_index - 1];
                    color.r /= prev_color.r;
                    color.g /= prev_color.g;
                    color.b /= prev_color.b;
                }

                if (level_from_end == 0) {
                    mGraphicsContexts[0].apply(draw_context);
                    drawExpandSSS_(draw_context, view_index, dst.mRenderBuffer,
                                   source.mTextureSampler, color, 1.0f);
                    ctx.mSSSTexBufs[pass] = &source;
                } else {
                    mGraphicsContexts[1].apply(draw_context);
                    drawExpandSSS_(draw_context, view_index, dst.mRenderBuffer,
                                   source.mTextureSampler, color, 1.0f);
                    if (mFlags & Flag_ReduceResult) {
                        mGraphicsContexts[0].apply(draw_context);
                        drawReduce_(draw_context, view_index, dst.mRenderBuffer,
                                    dst.mTextureSampler, true, 1.0f);
                    }
                }
            } else if (mFlags & Flag_WeightMergeSSS) {
                const TexBuf& dst = level_from_end == 0 ?
                                        source :
                                        (level_from_end == 1 ? ctx.mBlurReduceTexBufs[level - 1] :
                                                               ctx.mTempReduceTexBufs[level - 1]);

                if (mFlags & Flag_WeightMergeReduce) {
                    mGraphicsContexts[0].apply(draw_context);
                    drawReduce_(draw_context, view_index, source.mRenderBuffer,
                                source.mTextureSampler, true, 1.0f);
                }

                const s32 color_index = sead::Mathi::min(level_from_end, 2);
                if (level_from_end == 0) {
                    mGraphicsContexts[0].apply(draw_context);
                    drawWeightMerge_(draw_context, view_index, color_index, dst.mRenderBuffer,
                                     source.mTextureSampler,
                                     ctx.mColorReduceTexBufs[level].mTextureSampler, 1.0f);
                    ctx.mSSSTexBufs[pass] = &source;
                } else {
                    mGraphicsContexts[1].apply(draw_context);
                    drawWeightMerge_(draw_context, view_index, color_index, dst.mRenderBuffer,
                                     source.mTextureSampler,
                                     ctx.mColorReduceTexBufs[level].mTextureSampler, 1.0f);
                    if (mFlags & Flag_ReduceResult) {
                        mGraphicsContexts[0].apply(draw_context);
                        drawReduce_(draw_context, view_index, dst.mRenderBuffer,
                                    dst.mTextureSampler, true, 1.0f);
                    }
                }
            } else {
                ctx.mTempTexBuf.init(draw_context,
                                     allocTexture_(draw_context, sead::SafeString("blur_temp"),
                                                   TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                   source.mWidth, source.mHeight));
                ctx.mTempTexBuf.mIsAllocated = true;
                ctx.mTempTexBuf.mIsUsed = false;

                mGraphicsContexts[0].apply(draw_context);
                drawBlur_(draw_context, view_index, ctx.mTempTexBuf.mRenderBuffer,
                          source.mTextureSampler, source.mTextureSampler,
                          ctx.mColorReduceTexBufs[level].mTextureSampler, false, 0.5f);
                drawBlur_(draw_context, view_index, source.mRenderBuffer,
                          ctx.mTempTexBuf.mTextureSampler, ctx.mTempTexBuf.mTextureSampler,
                          ctx.mColorReduceTexBufs[level].mTextureSampler, true, 0.5f);
                ctx.mTempTexBuf.release();

                if (level_from_end == 0) {
                    ctx.mSSSTexBufs[pass] = &source;
                } else {
                    TexBuf& dst = level_from_end == 1 ? ctx.mBlurReduceTexBufs[level - 1] :
                                                        ctx.mTempReduceTexBufs[level - 1];
                    mGraphicsContexts[4].apply(draw_context);
                    drawReduce_(draw_context, view_index, dst.mRenderBuffer, source.mTextureSampler,
                                false, 1.0f / static_cast<f32>(level_from_end + 1));
                }
            }
        }

        sead::FormatFixedSafeString<64> name("SSS Buffer %d", pass);
        for (s32 i = level_base + 1; i < level_base + mBlurLevelNum; i++)
            ctx.mTempReduceTexBufs[i].release();
    }

    ctx.mModelDepthTexBuf.release();
    ctx.mModelSSSColorTexBuf.release();

    for (s32 i = 0; i < cMaxReduceLevelNum; i++)
        ctx.mColorReduceTexBufs[i].release();

    // The SSS buffers of the view are merged into the merged SSS buffer.
    if (mFlags & Flag_MergeSSS) {
        const TexBuf* sss0 = ctx.mSSSTexBufs[0];
        ctx.mMergedSSSTexBuf.init(draw_context,
                                  allocTexture_(draw_context, sead::SafeString("merged sss"),
                                                TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                sss0->mWidth, sss0->mHeight));
        ctx.mMergedSSSTexBuf.mIsAllocated = true;
        ctx.mMergedSSSTexBuf.mIsUsed = false;

        mGraphicsContexts[0].apply(draw_context);
        drawMerge_(draw_context, view_index, ctx.mMergedSSSTexBuf.mRenderBuffer,
                   ctx.mSSSTexBufs[2]->mTextureSampler, ctx.mSSSTexBufs[1]->mTextureSampler,
                   ctx.mSSSTexBufs[0]->mTextureSampler,
                   (mFlags & Flag_ReducedSSS) ? &ctx.mReducedSSSTexBuf.mTextureSampler : nullptr,
                   ctx.mModelDepthTexBuf.mTextureSampler);
    }

    for (s32 i = 0; i < cMaxReduceLevelNum; i++)
        ctx.mBlurReduceTexBufs[i].release();

    // The merged SSS buffer is expanded back to the resolution of the model: either into the full
    // difference SSS buffer, which the reduced model light is blended into, or into the expand SSS
    // buffer.
    if (mFlags & Flag_ExpandSSS) {
        if (mFlags & Flag_FullDifSSS) {
            ctx.mFullDifSSSTexBuf.init(
                draw_context,
                allocTexture_(draw_context, sead::SafeString("full dif sss"),
                              TextureFormat::cTextureFormat_R11_G11_B10_float,
                              ctx.mReducedSSSTexBuf.mWidth, ctx.mReducedSSSTexBuf.mHeight));
            ctx.mFullDifSSSTexBuf.mIsAllocated = true;
            ctx.mFullDifSSSTexBuf.mIsUsed = false;

            mGraphicsContexts[0].apply(draw_context);
            drawReduce_(draw_context, view_index, ctx.mFullDifSSSTexBuf.mRenderBuffer,
                        ctx.mReducedSSSTexBuf.mTextureSampler, true, 1.0f);
            mGraphicsContexts[5].apply(draw_context);
            drawReduce_(draw_context, view_index, ctx.mFullDifSSSTexBuf.mRenderBuffer,
                        ctx.mMergedSSSTexBuf.mTextureSampler, true, 0.5f);
        } else {
            u32 width = ctx.mMergedSSSTexBuf.mWidth;
            u32 height = ctx.mMergedSSSTexBuf.mHeight;
            if (mFlags & Flag_ExpandSSSSize2) {
                width <<= 1;
                height <<= 1;
            }

            ctx.mExpandSSSTexBuf.init(draw_context,
                                      allocTexture_(draw_context, sead::SafeString("expand sss"),
                                                    TextureFormat::cTextureFormat_R11_G11_B10_float,
                                                    width, height));
            ctx.mExpandSSSTexBuf.mIsAllocated = true;
            ctx.mExpandSSSTexBuf.mIsUsed = false;

            mGraphicsContexts[0].apply(draw_context);
            drawReduce_(draw_context, view_index, ctx.mExpandSSSTexBuf.mRenderBuffer,
                        ctx.mMergedSSSTexBuf.mTextureSampler, true, 1.0f);
        }

        // The merged SSS buffer is only needed to expand it; without the expand pass the caller
        // samples it through getSSSBufferSampler() and it stays alive.
        ctx.mMergedSSSTexBuf.release();
    }

    ctx.mReducedSSSTexBuf.release();
}

// NON_MATCHING: identical logic; the texture assignment inside the inlined applyTextureData has
// the addresses of its arguments computed in the opposite order for both render targets, and the
// texture argument of the sampler update is set up earlier.
void SSSSS::TexBuf::init(agl::DrawContext*, const agl::TextureData* texture_data) const {
    u32 width = texture_data->getWidth();
    const s32 min_height = texture_data->getMinHeight_();
    const TextureFormat format = texture_data->getTextureFormat();
    u32 height = texture_data->getHeight();

    mTextureData = texture_data;
    // The depth formats follow the color formats, so the depth ones form the last four entries.
    mIsDepth = format >= TextureFormat::cTextureFormat_Depth_16 &&
               format <= TextureFormat::cTextureFormat_Depth_32_float_Stencil_8;

    mTextureSampler.applyTextureData(*mTextureData);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 1;
    mTextureSampler.setDirtyFlag(4);

    if (width <= 1)
        width = 1;
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    if (mIsDepth) {
        mRenderTargetDepth.applyTextureData(*mTextureData);
    } else {
        mRenderTargetColor.applyTextureData(*mTextureData);

        const f32 width_f = static_cast<f32>(width);
        const f32 height_f = static_cast<f32>(height);

        mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
        mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width_f, height_f));
        mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    }

    mWidth = width;
    mHeight = height;

    mViewport.setByFrameBuffer(mRenderBuffer);
}

SSSSS::Context::Context() : mFlags(0) {}

// NON_MATCHING: identical logic; sead::GraphicsContext is 0x78 bytes in this tree while the
// original's is 0x74, so every member after the six graphics contexts sits 0x18 bytes further along
// in the object than in the original binary.
SSSSS::SSSSS()
    : mFlags(0), mContexts(), mCallbackDelegate(nullptr), mBlurColor(1.56f, 0.4f, 0.2f, 1.0f),
      mBlurScale(1.0f), mModelLightLevel(1), mBlurPassNum(3), mColorLevelNum(2), mBlurLevelNum(3),
      mMergeDepthScale(10.0f),
      mSSSColor{sead::Color4f::cBlack, sead::Color4f::cBlack, sead::Color4f::cBlack} {
    // The per-level colours are initialised to black first; the original initialises them the same
    // way, so the stores are kept.
    mSSSColor[0] = sead::Color4f(0.333f, 0.791f, 0.993f, 1.0f);
    mSSSColor[1] = sead::Color4f(0.231f, 0.205f, 0.006f, 1.0f);
    mSSSColor[2] = sead::Color4f(0.436f, 0.004f, 0.001f, 1.0f);
}

// NON_MATCHING: identical logic; sead::GraphicsContext is 0x78 bytes in this tree while the
// original's is 0x74, so the members the destructor destroys sit 0x18 bytes further along in the
// object than in the original binary.
SSSSS::~SSSSS() = default;

// NON_MATCHING: identical logic; sead::GraphicsContext is 0x78 bytes in this tree while the
// original's is 0x74, so every graphics context after the first and every member after them sits
// further along than in the original binary, which also reorders the register allocation.
void SSSSS::initialize(s32 view_num, sead::Heap* heap) {
    mFlags |= Flag_Initialized | Flag_SSSColor | Flag_MergeSSS | Flag_ExpandSSS;

    if (view_num > 0)
        mContexts.tryAllocBuffer(view_num, heap);

    for (s32 i = 0; i < mContexts.size(); i++) {
        Context& context = mContexts[i];
        context.mIndex = i;
        context.mSSSTexBufs.tryAllocBuffer(3, heap);
        context.mBlurReduceTexBufs.tryAllocBuffer(cMaxReduceLevelNum, heap);
        context.mColorReduceTexBufs.tryAllocBuffer(cMaxReduceLevelNum, heap);
        context.mTempReduceTexBufs.tryAllocBuffer(cMaxReduceLevelNum, heap);
    }

    mGraphicsContexts[0].setDepthTestEnable(false);
    mGraphicsContexts[0].setDepthWriteEnable(false);
    mGraphicsContexts[0].setBlendEnable(0, false);

    // One graphics context per kind of pass: additive, source alpha over one, source alpha only,
    // source alpha over one minus source alpha, and a maximum of source and destination.
    setUpBlendGraphicsContext(mGraphicsContexts[1], 2, 2, 2, 2, 1, 1);
    setUpBlendGraphicsContext(mGraphicsContexts[2], 5, 5, 2, 2, 1, 1);
    setUpBlendGraphicsContext(mGraphicsContexts[3], 5, 5, 1, 1, 1, 1);
    setUpBlendGraphicsContext(mGraphicsContexts[4], 5, 5, 6, 6, 1, 1);
    setUpBlendGraphicsContext(mGraphicsContexts[5], 2, 2, 2, 2, 5, 5);

    // The sampler the buffers that have no texture yet are read with starts out on the default
    // white texture.
    mTextureData = utl::PrimitiveTexture::instance()->getTextureSampler(2)->getTextureData();
    mTextureSampler.applyTextureData(mTextureData);
    mDebugTexturePage.setUp(view_num, sead::SafeString("SSSSS"), heap);
}

void SSSSS::calcView(s32 view_index, const agl::cull::ViewFrustumCulling& view_frustum) {
    if (!(mFlags & Flag_Initialized))
        return;

    mContexts[view_index].mViewFrustumCulling = view_frustum;
}

void SSSSS::calcGPU() const {}

void SSSSS::calcViewGPU(s32) const {}

void SSSSS::release(s32 view_index) const {
    Context& ctx = mContexts[view_index];
    if (mFlags & Flag_Initialized)
        ctx.mFlags &= ~Context::Flag_Built;

    ctx.mMergedSSSTexBuf.release();
    ctx.mExpandSSSTexBuf.release();
    ctx.mFullDifSSSTexBuf.release();
    if (mFlags & Flag_UseModelLight)
        ctx.mModelLightTexBuf.release();
}

// NON_MATCHING: identical logic; the compiler lays the flag tests out in a different order and the
// default sampler sits further along in the object than in the original (sead::GraphicsContext is
// longer in this tree, see the note on SSSSS).
const TextureSampler& SSSSS::getSSSBufferSampler(s32 view_index) const {
    if (!(mFlags & Flag_Initialized))
        return mTextureSampler;

    if (mFlags & Flag_UseModelLight)
        return mContexts[view_index].mModelLightTexBuf.mTextureSampler;
    if (!(mFlags & Flag_MergeSSS))
        return mTextureSampler;
    if (mFlags & Flag_ExpandSSS) {
        if (mFlags & Flag_FullDifSSS)
            return mContexts[view_index].mFullDifSSSTexBuf.mTextureSampler;
        return mContexts[view_index].mExpandSSSTexBuf.mTextureSampler;
    }
    return mContexts[view_index].mMergedSSSTexBuf.mTextureSampler;
}

// NON_MATCHING: identical logic; the compiler hoists the texel size computation to the top of the
// function, spills the weight parameter to the stack instead of keeping it in a callee-saved
// floating point register and allocates the rest of the registers differently, which reschedules
// most of the function.
void SSSSS::drawReduce_(agl::DrawContext* draw_context, s32 view_index,
                        const agl::RenderBuffer& render_buffer,
                        const agl::TextureSampler& texture_sampler, bool is_first,
                        f32 weight) const {
    (void)view_index;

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

    if (is_first) {
        // The source and the destination are the same buffer, so the reduction is drawn into a
        // temporary first and out of it into the destination afterwards.
        const RenderTargetColor* color_target = render_buffer.getRenderTargetColor(0);

        u32 tmp_width = color_target->getWidth();
        if (tmp_width <= 1)
            tmp_width = 1;
        const s32 tmp_min_height = color_target->getMinHeight_();
        u32 tmp_height = color_target->getHeight();
        if (tmp_min_height > static_cast<s32>(tmp_height))
            tmp_height = static_cast<u32>(tmp_min_height);

        TexBuf tmp;
        tmp.init(draw_context,
                 allocTexture_(draw_context, sead::SafeString(), color_target->getTextureFormat(),
                               tmp_width, tmp_height));
        tmp.mIsAllocated = true;
        tmp.mIsUsed = false;

        tmp.mRenderBuffer.bind(draw_context);
        {
            sead::Viewport viewport(tmp.mRenderBuffer);
            viewport.apply(draw_context, tmp.mRenderBuffer);
        }

        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(cReduceProgramIndex);
        program = program->getVariation(program->getVariationMacros()[1].mVariationNum);
        program->activate(draw_context, true);
        {
            UniformLocation* uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 2, &texel_size);
            uniform = program->getUniform(1);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &weight);
        }
        texture_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
        render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

        render_buffer.bind(draw_context);
        {
            sead::Viewport viewport(render_buffer);
            viewport.apply(draw_context, render_buffer);
        }
        program = program->getVariation(program->getVariationMacros()[1].mVariationNum +
                                        program->getVariationMacros()[0].mVariationNum);
        program->activate(draw_context, true);
        {
            UniformLocation* uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 2, &texel_size);
            uniform = program->getUniform(1);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &weight);
        }
        tmp.mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
        render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

        tmp.release();
    } else {
        render_buffer.bind(draw_context);
        {
            sead::Viewport viewport(render_buffer);
            viewport.apply(draw_context, render_buffer);
        }

        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(cReduceProgramIndex);
        program = program->getVariation(0);
        program->activate(draw_context, true);
        {
            UniformLocation* uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 2, &texel_size);
            uniform = program->getUniform(1);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &weight);
        }
        texture_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
        render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    }
}

// NON_MATCHING: identical logic; the compiler spills the weight parameter to the stack instead of
// keeping it in a callee-saved floating point register and saves fewer registers, which changes the
// order of the uniform setup.
void SSSSS::drawExpandSSS_(agl::DrawContext* draw_context, s32 view_index,
                           const agl::RenderBuffer& render_buffer,
                           const agl::TextureSampler& texture_sampler, const sead::Color4f& color,
                           f32 weight) const {
    (void)view_index;

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cExpandSSSProgramIndex);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &color);
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &weight);

    texture_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

void SSSSS::drawWeightMerge_(agl::DrawContext* draw_context, s32 view_index, s32 color_index,
                             const agl::RenderBuffer& render_buffer,
                             const agl::TextureSampler& texture_sampler0,
                             const agl::TextureSampler& texture_sampler1, f32 weight) const {
    (void)view_index;
    (void)weight;

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cWeightMergeProgramIndex);
    program = program->getVariation(program->getVariationMacros()[0].mVariationNum * color_index);
    program->activate(draw_context, true);

    texture_sampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
    texture_sampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; the compiler spills the weight parameter to the stack instead of
// keeping it in a callee-saved floating point register, uses a smaller stack frame and schedules
// the uniform setup differently, which makes the function a few bytes shorter than the original.
// The blur colour and scale also sit further along in the object because sead::GraphicsContext is
// longer in this tree (see the note on SSSSS).
void SSSSS::drawBlur_(agl::DrawContext* draw_context, s32 view_index,
                      const agl::RenderBuffer& render_buffer,
                      const agl::TextureSampler& texture_sampler0,
                      const agl::TextureSampler& texture_sampler1,
                      const agl::TextureSampler& texture_sampler2, bool is_first,
                      f32 weight) const {
    const Context& ctx = mContexts[view_index];

    const TextureData& texture_data = texture_sampler0.getTextureData();
    u32 width = texture_data.getWidth();
    if (width <= 1)
        width = 1;
    const s32 min_height = texture_data.getMinHeight_();
    u32 height = texture_data.getHeight();
    if (min_height > static_cast<s32>(height))
        height = static_cast<u32>(min_height);

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cBlurProgramIndex);
    s32 variation_index = 0;
    if (is_first)
        variation_index = program->getVariationMacros()[0].mVariationNum;
    if (mFlags & Flag_SSSColor)
        variation_index += program->getVariationMacros()[1].mVariationNum;
    program = program->getVariation(variation_index);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid()) {
        const f32 half_width =
            ctx.mViewFrustumCulling.mAspect * ctx.mViewFrustumCulling.mTanHalfFovy;
        const sead::Vector2f value(half_width, ctx.mViewFrustumCulling.mTanHalfFovy);
        uniform->setUniformNVN(draw_context, 2, &value);
    }
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &ctx.mViewFrustumCulling.mOffset);
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 3, &mBlurColor);
    uniform = program->getUniform(3);
    if (uniform->isValid()) {
        const sead::Vector2f texel_size(1.0f / static_cast<f32>(width),
                                        1.0f / static_cast<f32>(height));
        uniform->setUniformNVN(draw_context, 2, &texel_size);
    }
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &mBlurScale);
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &weight);

    texture_sampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
    texture_sampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);
    texture_sampler2.activate(draw_context, program->getSamplerLocation(2), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; the compiler reads the frustum distances for the uniforms straight
// from the view frustum instead of copying them to the stack and schedules the uniform setup
// differently, which makes the function a few bytes shorter than the original. The merge depth
// scale also sits further along in the object because sead::GraphicsContext is longer in this tree
// (see the note on SSSSS).
void SSSSS::drawMerge_(agl::DrawContext* draw_context, s32 view_index,
                       const agl::RenderBuffer& render_buffer,
                       const agl::TextureSampler& texture_sampler0,
                       const agl::TextureSampler& texture_sampler1,
                       const agl::TextureSampler& texture_sampler2,
                       const agl::TextureSampler* reduced_texture_sampler,
                       const agl::TextureSampler& depth_texture_sampler) const {
    const Context& ctx = mContexts[view_index];

    render_buffer.bind(draw_context);
    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cMergeProgramIndex);
    s32 variation_index = 0;
    if (mFlags & Flag_MergeSSSFirstVariation)
        variation_index = program->getVariationMacros()[0].mVariationNum;
    if (reduced_texture_sampler != nullptr)
        variation_index += program->getVariationMacros()[1].mVariationNum;
    program = program->getVariation(variation_index);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &mMergeDepthScale);
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &ctx.mViewFrustumCulling.mNearDistance);
    uniform = program->getUniform(2);
    if (uniform->isValid()) {
        const f32 depth_range =
            ctx.mViewFrustumCulling.mFarDistance - ctx.mViewFrustumCulling.mNearDistance;
        uniform->setUniformNVN(draw_context, 1, &depth_range);
    }
    uniform = program->getUniform(3);
    if (uniform->isValid()) {
        const f32 depth_ratio =
            1.0f - ctx.mViewFrustumCulling.mNearDistance / ctx.mViewFrustumCulling.mFarDistance;
        uniform->setUniformNVN(draw_context, 1, &depth_ratio);
    }

    texture_sampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
    texture_sampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);
    texture_sampler2.activate(draw_context, program->getSamplerLocation(2), -1, false);
    if (reduced_texture_sampler != nullptr)
        reduced_texture_sampler->activate(draw_context, program->getSamplerLocation(3), -1, false);
    depth_texture_sampler.activate(draw_context, program->getSamplerLocation(4), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
    render_buffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

}  // namespace agl::lght
