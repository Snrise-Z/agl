#include "effect/aglFxNormalDrawer.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureData.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::fx {

namespace {

/// The shader the height-to-normal pass is drawn with.
constexpr s32 cNormalDrawerProgramIndex = 148;

}  // namespace

NormalDrawer::NormalDrawer()
    : IParameterIO("aglNmdw", 0), mFlags(0), mViewIndex(0),
      mEnable(true, "is_enable", "有効", &mParamObj),
      mResolutionMode(cResolutionMode_Full, "resolutionMode", "バッファ解像度", &mParamObj) {
    addObj(&mParamObj, "NormalDrawer");
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mEnable = true;
    mFlags |= Flag_HeightToNormal;
}

NormalDrawer::~NormalDrawer() {
    mContexts.freeBuffer();
    mDebugTexturePage.cleanUp();
}

void NormalDrawer::initialize(s32 num, sead::Heap* heap) {
    mContexts.tryAllocBuffer(num, heap, 8);

    Context* contexts = mContexts.getBufferPtr();
    const s32 context_num = mContexts.size();
    for (s32 i = 0; i != context_num; ++i) {
        Context& context = contexts[i];
        if (i == 0) {
            context.mUniformBlock.startDeclare(4, heap);
            context.mUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
        } else {
            context.mUniformBlock.declare(mContexts[0].mUniformBlock);
        }
        context.mUniformBlock.create(heap, 2, 1);

        context.mSamplers[0].mSamplerObject.mMagFilter = 0;
        context.mSamplers[0].mSamplerObject.mMinFilter = 0;
        context.mSamplers[0].mSamplerObject.mMipFilter = 0;
        context.mSamplers[0].setDirtyFlag(4);

        context.mTextureData = nullptr;
        context.mNormalTextureData = nullptr;
        context.mHeightTextureData = nullptr;
        context.mIsBufferCreated = false;
        context.mIsTextureReleased = false;
        context.mResolutionFlags = -1;
    }

    mDebugTexturePage.setUp(num, sead::SafeString("NormalDrawer"), heap);
}

// NON_MATCHING: the compiler addresses the uniform blocks through the memory address member
// instead of the original's running context pointer and uses a narrower loop counter; the same
// view index and GPU addresses are written.
void NormalDrawer::calc() {
    mViewIndex = static_cast<u8>(1 - mViewIndex);

    Context* context = mContexts.getBufferPtr();
    const s32 num = mContexts.size();
    for (s32 i = 0; i != num; ++i, ++context) {
        context->mUniformBlock.mViewIndex = mViewIndex;
        context->mUniformBlock.mGpuAddr =
            context->mUniformBlock.mMemAddr.getAlignmentAddress() +
            mViewIndex * context->mUniformBlock.mViewStride * context->mUniformBlock.mStride;
    }
}

// NON_MATCHING: clang splits the element-wise Matrix44CalcCommon::copy into scalar moves instead
// of the original's vector moves, so the 3x4 copy is written through memcpy; the same matrix is
// inverted and the same uniform data is written.
void NormalDrawer::calcGPU(s32 index, const sead::Matrix34f& mtx, f32 a, f32 b, f32 c,
                           f32 d) const {
    if (!mEnable.ref())
        return;

    Context& context = mContexts[index];

    sead::Matrix44f mtx44;
    memcpy(static_cast<void*>(&mtx44), &mtx, sizeof(mtx));
    memcpy(static_cast<void*>(&mtx44.m[3][0]), &sead::Vector4f::ew, sizeof(sead::Vector4f));

    sead::Matrix44f inv;
    inv.setInverse(mtx44);

    f32 value = a;
    context.mUniformBlock.setData_(context.mUniformBlock.mGpuAddr, 0, &value, 0, 1);

    value = b - a;
    context.mUniformBlock.setData_(context.mUniformBlock.mGpuAddr, 1, &value, 0, 1);

    const sead::Vector2f inverse_size(1.0f / c, 1.0f / d);
    context.mUniformBlock.setData_(context.mUniformBlock.mGpuAddr, 2, &inverse_size, 0, 1);

    context.mUniformBlock.setData_(context.mUniformBlock.mGpuAddr, 3, &inv, 0, 4);

    const GPUMemAddrBase addr(context.mUniformBlock.mMemAddr, context.mUniformBlock.mViewStride *
                                                                  context.mUniformBlock.mViewIndex *
                                                                  context.mUniformBlock.mStride);
    addr.flushCPUCache(context.mUniformBlock.mSize);
}

// NON_MATCHING: the compiler keeps the allocated texture in a different temporary for the return
// value and schedules the sampler update before the context store; the same buffer is allocated,
// bound to its sampler and returned.
TextureData* NormalDrawer::createNormalBuffer_(DrawContext* draw_context, s32 index, u32 width,
                                               u32 height, bool clear, bool is_height) const {
    Context& context = mContexts[index];

    if (!is_height) {
        if (context.mNormalTextureData != nullptr) {
            utl::DynamicTextureAllocator::instance()->free(context.mNormalTextureData);
            context.mNormalTextureData = nullptr;
            context.mIsTextureReleased = true;
        }

        if (context.mHeightTextureData != nullptr) {
            utl::DynamicTextureAllocator::instance()->free(context.mHeightTextureData);
            context.mHeightTextureData = nullptr;
        }

        context.mIsBufferCreated = true;
    }

    const f32 width_f = width;
    const f32 height_f = height;
    context.mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width_f, height_f);

    TextureData* texture = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, sead::SafeString("Normal_drawer_buffer"),
        TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, width, height, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    if (is_height) {
        context.mHeightTextureData = texture;
        context.mSamplers[2].applyTextureData(*texture);
    } else {
        context.mNormalTextureData = texture;
        context.mSamplers[1].applyTextureData(*texture);
    }
    context.mTextureData = texture;

    if (clear)
        clearNormalBuffer(draw_context, index);

    return context.mTextureData;
}

void NormalDrawer::release(s32 index) const {
    Context& context = mContexts[index];

    if (context.mNormalTextureData != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mNormalTextureData);
        context.mNormalTextureData = nullptr;
        context.mIsTextureReleased = true;
    }

    if (context.mHeightTextureData != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mHeightTextureData);
        context.mHeightTextureData = nullptr;
    }

    context.mIsBufferCreated = false;
}

void NormalDrawer::clearNormalBuffer(DrawContext* draw_context, s32 index) const {
    Context& context = mContexts[index];

    context.mRenderTargetColor.applyTextureData(*context.mTextureData);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    context.mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor,
                                sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
}

// NON_MATCHING: the compiler copies the depth target's view parameters one field at a time instead
// of combining the array slice, mip level and second flag byte into one 32-bit access, allocates
// the height buffer with the sampler update before the context store and keeps the second context
// pointer in a different temporary; the same buffers are created, the same targets are bound and
// the same buffer is cleared.
void NormalDrawer::preDraw(DrawContext* draw_context, s32 index,
                           const RenderTargetDepth& depth) const {
    if (!mEnable.ref())
        return;

    Context& context = mContexts[index];
    const cResolutionMode mode = getResolutionMode();

    u32 resolution_flags = 0;
    if (mode == cResolutionMode_Full)
        resolution_flags |= 1 << cResolutionMode_Full;
    if (mode == cResolutionMode_Half)
        resolution_flags |= 1 << cResolutionMode_Half;
    if (mode == cResolutionMode_Quarter)
        resolution_flags |= 1 << cResolutionMode_Quarter;

    if (context.mResolutionFlags != static_cast<s32>(resolution_flags)) {
        context.mResolutionFlags = static_cast<s32>(resolution_flags);
        context.mIsBufferCreated = false;
    }

    u32 width = sead::Mathu::max(static_cast<u32>(depth.getWidth()), 1u);
    const s32 min_height = depth.getMinHeight_();
    u32 height = min_height > depth.getHeight() ? min_height : depth.getHeight();
    if (mode == cResolutionMode_Quarter) {
        width >>= 2;
        height >>= 2;
    }

    if (!context.mIsBufferCreated)
        createNormalBuffer_(draw_context, index, width, height, false, false);

    if (mFlags & Flag_HeightToNormal)
        createNormalBuffer_(draw_context, index, width, height, false, true);

    RenderTargetDepth* depth_target = nullptr;
    if (mode != cResolutionMode_Quarter) {
        context.mRenderTargetDepth.applyRenderTarget(depth);
        depth_target = &context.mRenderTargetDepth;
    }
    context.mRenderBuffer.setRenderTargetDepth(depth_target);

    const f32 width_f = width;
    const f32 height_f = height;
    context.mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width_f, height_f);

    context.mRenderTargetColor.applyTextureData(*context.mTextureData);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    clearNormalBuffer(draw_context, index);
}

// NON_MATCHING: the compiler places the graphics context and the uniform address in different
// frame slots, which shifts the frame layout; the same shader is activated, the same samplers are
// bound and the same quad is drawn.
void NormalDrawer::drawHeight2Normal(DrawContext* draw_context, const Context& context,
                                     const TextureSampler& height_sampler,
                                     const TextureSampler& input_sampler) const {
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cNormalDrawerProgramIndex);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setColorMask(graphics_context.getColorMask() | 0xF);
    graphics_context.apply(draw_context);

    program = program->getVariation(0);
    program->activate(draw_context, true);
    height_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
    input_sampler.activate(draw_context, program->getSamplerLocation(1), -1, false);

    const u64 addr = nvnBufferGetAddress(context.mUniformBlock.getBufferObj()) +
                     context.mUniformBlock.mViewStride * context.mUniformBlock.mViewIndex *
                         context.mUniformBlock.mStride;
    context.mUniformBlock.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                                     program->getUniformBlockLocation(0), 0,
                                     context.mUniformBlock.mSize);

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
}

void NormalDrawer::postDraw(DrawContext* draw_context, s32 index,
                            const TextureData* texture) const {
    Context& context = mContexts[index];

    if (texture != nullptr)
        context.mSamplers[0].applyTextureData(*texture);

    if (!(mFlags & Flag_HeightToNormal))
        return;

    context.mTextureData = context.mNormalTextureData;

    context.mRenderTargetColor.applyTextureData(*context.mTextureData);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    drawHeight2Normal(draw_context, context, context.mSamplers[2], context.mSamplers[0]);

    utl::DynamicTextureAllocator::instance()->free(context.mHeightTextureData);
    context.mHeightTextureData = nullptr;
}

}  // namespace agl::fx
