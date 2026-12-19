#include "lght/aglPlanarReflection.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::lght {

namespace {

/// Bit 0 of the flags aligns the reflection buffers and gives the depth buffer a HiZ buffer.
constexpr u32 cFlagUseHiZ = 1;

/// The program the reflection buffer is blurred with.
constexpr s32 cBlurProgramIndex = 141;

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

PlanarReflection::PlanarReflection()
    : agl::utl::IParameterIO("pref", 0), mFlags(cFlagUseHiZ), mpCallback(nullptr),
      mStart(0.0f, "start", "開始", &mParam), mEnd(-200.0f, "end", "終了", &mParam),
      mBlurType(0, "blur_type", "ブラータイプ", &mParam),
      mBlurNum(0, "blur_num", "ブラー回数 ", &mParam),
      mBlurKernel(sead::Vector2f::ones, "blur_kernel", "ブラー大きさ(1.0標準)", &mParam),
      mColor(sead::Color4f::cBlack, "color", "クリアカラー", &mParam),
      mScale(sead::Vector2f::ones, "scale", "レンダリングスケール", &mParam),
      mScaleReduce(sead::Vector2f::ones, "scale_reduce", "縮小スケール(0.5推奨)", &mParam),
      mDir(sead::Vector3f::ey, "dir", "方向", &mParam), mHeight(0.0f, "height", "高さ", &mParam) {
    addObj(&mParam, "pref");
}

__attribute__((flatten, noinline)) PlanarReflection::~PlanarReflection() {
    mContexts.freeBuffer();
}

// NON_MATCHING: the same contexts are initialised with the same values; the compiler only chooses a
// different base pointer for the loop (the original addresses the members relative to the end of
// the context) and keeps the loop counter in a different form.
void PlanarReflection::initialize(s32 view_num, sead::Heap* heap) {
    mContexts.tryAllocBuffer(view_num, heap, 8);

    for (u32 i = 0; i < static_cast<u32>(mContexts.size()); ++i) {
        Context& context = mContexts[i];

        context.mColorTexture = nullptr;
        context.mDepthTexture = nullptr;
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mSampler.applyTextureData(
            utl::PrimitiveTexture::instance()->getTextureSampler(7)->getTextureData());
        context.mViewMatrix = sead::Matrix34f::ident;
        context.mCamera.setMatrix(sead::Matrix34f::ident);
    }

    mDebugTexturePage.setUp(view_num, "PlanarReflection", heap);
}

// NON_MATCHING: the same view matrix is copied, mirrored, flipped and inverted in the same order
// with the same values. Only code generation differs: our sead materialises the identity reflection
// and flip matrices from the shared sead::Matrix34f::ident constant instead of storing their
// elements as immediates, and it allocates registers and schedules the arithmetic differently.
void PlanarReflection::calcView(s32 view_index, const sead::Camera& camera) {
    Context* context_ptr = &mContexts[0];
    if (static_cast<u32>(view_index) < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    context.mViewMatrix = camera.getMatrix();

    sead::Matrix34f world;
    sead::Matrix34CalcCommon<f32>::inverse(world, context.mViewMatrix);

    // Mirror the camera across the horizontal plane at the reflection height.
    sead::Matrix34f reflection = sead::Matrix34f::ident;
    reflection.m[1][1] = -1.0f;
    reflection.m[1][3] = mHeight.ref() * 2.0f;

    sead::Matrix34f mirror;
    mirror.setMul(reflection, world);

    // The mirror reverses the handedness of the camera; the extra flip keeps it.
    sead::Matrix34f flip = sead::Matrix34f::ident;
    flip.m[0][0] = -1.0f;

    sead::Matrix34f flipped;
    flipped.setMul(mirror, flip);

    sead::Matrix34f view;
    sead::Matrix34CalcCommon<f32>::inverse(view, flipped);

    context.mCamera.setMatrix(view);
    context.mCamera.updateViewMatrix();
}

// NON_MATCHING: the same passes run in the same order with the same arguments; only code generation
// differs. The original keeps the draw context and the texture names in different registers, gives
// the temporaries their own stack slots (so the frame is larger) and schedules the independent
// loads, stores and conversions in a different order. The operations and the control flow are
// identical.
void PlanarReflection::draw(DrawContext* draw_context, s32 view_index,
                            const RenderBuffer& render_buffer) {
    Context* context_ptr = &mContexts[0];
    if (static_cast<u32>(view_index) < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    // The reflection buffers are a scale of the area the view is drawn into.
    const sead::BoundBox2f& area = render_buffer.getPhysicalArea();
    u32 width = static_cast<u32>((area.getMax().x - area.getMin().x) * mScale.ref().x);
    u32 height = static_cast<u32>((area.getMax().y - area.getMin().y) * mScale.ref().y);
    if ((mFlags & cFlagUseHiZ) != 0) {
        width &= ~7u;
        height &= ~7u;
    }

    context.mColorTexture = allocator->alloc(
        draw_context, sead::SafeString("reflection_color"),
        TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm, width, height, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    GPUMemVoidAddr hiz_addr{};
    context.mDepthTexture =
        allocator->alloc(draw_context, sead::SafeString("reflection_depth"),
                         TextureFormat::cTextureFormat_Depth_32, width, height, 1, &hiz_addr,
                         static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    context.mRenderTargetColor.applyTextureData(*context.mColorTexture);
    context.mRenderTargetDepth.applyTextureData(*context.mDepthTexture);
    if ((mFlags & cFlagUseHiZ) != 0)
        context.mRenderTargetDepth.setHiZBuffer(GPUMemAddrBase(hiz_addr));

    context.mRenderBuffer.setVirtualSize(render_buffer.getVirtualSize());
    context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width, height);
    context.mRenderBuffer.setRenderTargetDepth(&context.mRenderTargetDepth);
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    context.mRenderBuffer.fastClear(
        draw_context, 0, sead::FrameBuffer::cColor | sead::FrameBuffer::cDepth,
        sead::Color4f(mColor.ref().r, mColor.ref().g, mColor.ref().b, 0.0f), 1.0f, 0, viewport,
        true);

    if (mpCallback != nullptr) {
        CallbackArg arg;
        arg.mViewIndex = view_index;
        arg.mDrawContext = draw_context;
        mpCallback->invoke(arg);
    }

    context.mRenderTargetColor.invalidateGPUCache(draw_context);
    allocator->free(context.mDepthTexture);
    context.mDepthTexture = nullptr;
    context.mRenderBuffer.setRenderTargetDepth(nullptr);

    // The blur kernel is normalised with the size of the reflection the sampler holds.
    const TextureData& sampler_texture = context.mSampler.getTextureData();
    const u32 sampler_width = sead::Mathu::max(static_cast<u32>(sampler_texture.getWidth()), 1u);
    const u32 sampler_height = sead::Mathi::max(sampler_texture.getMinHeight_(),
                                                static_cast<s32>(sampler_texture.getHeight()));
    const f32 inv_width = 1.0f / static_cast<f32>(sampler_width);
    const f32 inv_height = 1.0f / static_cast<f32>(sampler_height);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    // The reflection is reduced before it is blurred when a reduction scale is set.
    if (mScaleReduce.ref().x * mScaleReduce.ref().y < 1.0f) {
        const TextureData& color = *context.mColorTexture;
        const u32 reduce_width = static_cast<u32>(
            mScaleReduce.ref().x *
            static_cast<f32>(sead::Mathu::max(static_cast<u32>(color.getWidth()), 1u)));
        const u32 reduce_height =
            static_cast<u32>(mScaleReduce.ref().y *
                             static_cast<f32>(sead::Mathi::max(
                                 color.getMinHeight_(), static_cast<s32>(color.getHeight()))));

        TextureData* reduce = allocator->alloc(
            draw_context, sead::SafeString("reflection_reduce"), color.getTextureFormat(),
            reduce_width, reduce_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

        context.mRenderTargetColor.applyTextureData(*reduce);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(static_cast<f32>(reduce_width), static_cast<f32>(reduce_height)));
        context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, reduce_width, reduce_height);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport reduce_viewport(context.mRenderBuffer);
        reduce_viewport.apply(draw_context, context.mRenderBuffer);

        context.mSampler.applyTextureData(*context.mColorTexture);
        utl::ImageFilter2D::drawTexture(draw_context, context.mSampler, reduce_viewport,
                                        mScaleReduce.ref(), sead::Vector2f::zero);

        context.mRenderTargetColor.invalidateGPUCache(draw_context);
        allocator->free(context.mColorTexture);
        context.mColorTexture = reduce;
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cBlurProgramIndex);
    program->activate(draw_context, true);

    for (s32 i = 0; i < mBlurNum.ref(); ++i) {
        const TextureData& color = *context.mColorTexture;
        const u32 blur_width = sead::Mathu::max(static_cast<u32>(color.getWidth()), 1u);
        const u32 blur_height =
            sead::Mathi::max(color.getMinHeight_(), static_cast<s32>(color.getHeight()));

        TextureData* blur = allocator->alloc(
            draw_context, sead::SafeString("reflection_color_blur"), color.getTextureFormat(),
            blur_width, blur_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

        context.mRenderTargetColor.applyTextureData(*blur);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport blur_viewport(context.mRenderBuffer);
        blur_viewport.apply(draw_context, context.mRenderBuffer);

        context.mSampler.applyTextureData(*context.mColorTexture);
        context.mSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        sead::Vector4f blur_param;
        if (i % 2 == 1) {
            if (mBlurType.ref() == 2)
                blur_param.set(0.0f, mBlurKernel.ref().y * inv_height, 0.0f, 0.0f);
            else
                blur_param.set(mBlurKernel.ref().x * inv_width, 0.0f, 0.0f, 0.0f);
        } else {
            if (mBlurType.ref() < 2)
                blur_param.set(0.0f, mBlurKernel.ref().y * inv_height, 0.0f, 0.0f);
            else
                blur_param.set(mBlurKernel.ref().x * inv_width, 0.0f, 0.0f, 0.0f);
        }

        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &blur_param);

        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));

        context.mRenderTargetColor.invalidateGPUCache(draw_context);
        allocator->free(context.mColorTexture);
        context.mColorTexture = blur;
    }

    context.mSampler.applyTextureData(*context.mColorTexture);
}

void PlanarReflection::release(s32 view_index) {
    Context* context_ptr = &mContexts[0];
    if (static_cast<u32>(view_index) < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    if (context.mColorTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mColorTexture);
        context.mColorTexture = nullptr;
    }
}

}  // namespace agl::lght
