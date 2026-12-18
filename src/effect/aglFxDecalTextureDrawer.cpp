#include "effect/aglFxDecalTextureDrawer.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadBoundBox.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglDrawContext.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::fx {

namespace {

// The shader the decal texture passes are drawn with: variation 0 copies the source texture, while
// the destination pass picks one of variations 1 and 2 depending on the format of the destination.
constexpr s32 cDecalTextureProgramIndex = 147;

// The largest Gaussian kernel the blur supports.
constexpr s32 cMaxGaussianKernel = 5;

}  // namespace

// NON_MATCHING: identical logic; the temporary the GPU address of the uniform block is passed on
// through is placed in a different frame slot, which shifts the other frame slots, and a few
// independent loads are scheduled in a different order.
void DecalTextureDrawer::drawTextureAry(DrawContext* draw_context,
                                        const UniformBlock& uniform_block, TextureData* dst,
                                        s32 dst_array_slice, TextureData* src, s32, s32 blur_level,
                                        bool is_r8_format) {
    TextureSampler sampler;
    RenderBuffer render_buffer;
    RenderTargetColor render_target;

    // Only the color channels of a render target hold occlusion data; depth is neither tested nor
    // written.
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setColorMask((graphics_context.getColorMask() & ~0xF) | 0x7);
    graphics_context.apply(draw_context);

    // The two temporary textures the blur ping-pongs between are half the size of the destination
    // and are allocated as RGBA8 whatever the format of the destination is.
    s32 width = dst->getWidth();
    if (width < 2)
        width = 1;
    const s32 half_width = width >> 1;
    const f32 half_size = static_cast<f32>(half_width);

    render_buffer.setVirtualSize(sead::Vector2f(half_size, half_size));
    render_buffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, half_size, half_size));

    TextureData* tmp0 = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, "DecalTextureDrawer_tmp0", TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,
        half_width, half_width, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    TextureData* tmp1 = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, "DecalTextureDrawer_tmp1", TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,
        half_width, half_width, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    const utl::ImageFilter2D::GaussianKernel kernel =
        static_cast<utl::ImageFilter2D::GaussianKernel>(
            sead::Mathu::min(static_cast<u32>(blur_level), static_cast<u32>(cMaxGaussianKernel)));

    // First the source texture is copied into the first temporary texture.
    render_target.applyTextureData(*tmp1);
    render_buffer.setRenderTargetColor(0, &render_target);
    sampler.applyTextureData(*src);
    render_buffer.bind(draw_context);

    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cDecalTextureProgramIndex);

    // Every channel of the target is written and blending is off.
    {
        sead::GraphicsContext context;
        context.setDepthTestEnable(false);
        context.setDepthWriteEnable(false);
        context.setBlendEnable(0, false);
        context.setColorMask(context.getColorMask() | 0xF);
        context.apply(draw_context);
    }

    // Draw the quad the decal textures are rendered with, sampling the texture the sampler holds
    // with the given program.
    program = program->getVariation(0);
    program->activate(draw_context, true);
    sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    {
        const u64 addr =
            nvnBufferGetAddress(uniform_block.getBufferObj()) +
            uniform_block.mViewStride * uniform_block.mViewIndex * uniform_block.mStride;
        uniform_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                                 program->getUniformBlockLocation(0), 0, uniform_block.mSize);
    }

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const IndexStream& index_stream =
        utl::PrimitiveShape::instance()->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                     static_cast<NVNindexType>(index_stream.getFormat()),
                                     index_stream.getNumIndices(),
                                     nvnBufferGetAddress(index_stream.getBufferObj()));
    }

    render_target.invalidateGPUCache(draw_context);

    // Every blur level filters the first temporary texture into the second one and back.
    for (s32 i = 0; i <= blur_level; i++) {
        render_target.applyTextureData(*tmp0);
        render_buffer.setRenderTargetColor(0, &render_target);
        sampler.applyTextureData(*tmp1);
        render_buffer.bind(draw_context);

        {
            sead::Viewport viewport(render_buffer);
            viewport.apply(draw_context, render_buffer);
            utl::ImageFilter2D::drawGaussian(draw_context, sampler, viewport, kernel, true, true,
                                             sead::Vector2f::zero);
        }
        render_target.invalidateGPUCache(draw_context);

        render_target.applyTextureData(*tmp1);
        render_buffer.setRenderTargetColor(0, &render_target);
        sampler.applyTextureData(*tmp0);
        render_buffer.bind(draw_context);

        {
            sead::Viewport viewport(render_buffer);
            viewport.apply(draw_context, render_buffer);
            utl::ImageFilter2D::drawGaussian(draw_context, sampler, viewport, kernel, false, true,
                                             sead::Vector2f::zero);
        }
        render_target.invalidateGPUCache(draw_context);
    }

    // The result is written into the given slice of the destination texture, at its own size.
    const f32 size = static_cast<f32>(width);
    render_buffer.setVirtualSize(sead::Vector2f(size, size));
    render_buffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, size, size));

    render_target.applyTextureData(*dst, 0, dst_array_slice);
    render_buffer.setRenderTargetColor(0, &render_target);
    sampler.applyTextureData(*tmp1);
    render_buffer.bind(draw_context);

    {
        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);
    }

    program = detail::ShaderHolder::instance()->getShaderProgram(cDecalTextureProgramIndex);

    {
        sead::GraphicsContext context;
        context.setDepthTestEnable(false);
        context.setDepthWriteEnable(false);
        context.setBlendEnable(0, false);
        context.setColorMask(context.getColorMask() | 0xF);
        context.apply(draw_context);
    }

    // A single channel texture is sampled with a different variation than a four channel one.
    program = program->getVariation(is_r8_format ? 2 : 1);
    program->activate(draw_context, true);
    sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    {
        const u64 addr =
            nvnBufferGetAddress(uniform_block.getBufferObj()) +
            uniform_block.mViewStride * uniform_block.mViewIndex * uniform_block.mStride;
        uniform_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                                 program->getUniformBlockLocation(0), 0, uniform_block.mSize);
    }

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const IndexStream& dst_index_stream =
        utl::PrimitiveShape::instance()->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
    if (dst_index_stream.getNumIndices() != 0) {
        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        nvnCommandBufferDrawElements(command_buffer, dst_index_stream.getDrawPrimitive(),
                                     static_cast<NVNindexType>(dst_index_stream.getFormat()),
                                     dst_index_stream.getNumIndices(),
                                     nvnBufferGetAddress(dst_index_stream.getBufferObj()));
    }

    render_target.invalidateGPUCache(draw_context);

    utl::DynamicTextureAllocator::instance()->free(tmp0);
    utl::DynamicTextureAllocator::instance()->free(tmp1);
    draw_context->setBoundRenderBuffer(nullptr);
    draw_context->barrierTexture(1);
}

}  // namespace agl::fx
