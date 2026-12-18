#include "effect/aglFxRadialBlur.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "gsys/gsysGraphicsContextFields.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::fx {

namespace {

/// Debug feature: clear the intermediate reduce texture to black before the blur is drawn.
bool sIsDebugClear = false;

}  // namespace

// NON_MATCHING: the same values are written, but the four constant vectors are copied component by
// component instead of as two halves each.
RadialBlur::BlurParameter::BlurParameter()
    : mPosition(sead::Vector3f::zero), mBias(10.0f), mAttenuation(0.2f), mIsEnable(true),
      mDepthOffset(0.0f), mIsUseColor(true), mDivideNum(5), mSampleNum(6), mMode(1), mScale(0.5f),
      mIteration(8) {
    mValues[0] = sead::Vector4f::ones;
    mValues[1] = sead::Vector4f::ones;
    mValues[2] = sead::Vector4f::ones;
    mValues[3] = sead::Vector4f::ones;
    mValues[3].w = 0.0f;
}

RadialBlur::Context::~Context() {
    mScreenParams.freeBuffer();
    mIndices.freeBuffer();

    if (mReduceTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mReduceTexture);
        mReduceTexture = nullptr;
    }
    if (mHalfBufferTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mHalfBufferTexture);
        mHalfBufferTexture = nullptr;
    }
}

// NON_MATCHING: identical logic; the compiler evaluates the view-projection product differently
// and schedules the perspective divisions differently.
void RadialBlur::Context::calc(const SharedData& shared_data, const sead::Matrix34f& view,
                               const sead::Matrix44f& projection) {
    sead::Matrix44f transform;
    transform.setMul(projection, sead::Matrix44f(view));

    const s32 element_num = shared_data.mUsedNum;
    for (s32 i = 0; i < element_num; i++) {
        const BlurParameter& blur = shared_data.mElements[i];
        ScreenParameter& screen = mScreenParams[i];

        sead::Vector4f point;
        point.x = blur.mPosition.x + view(2, 0) * blur.mDepthOffset;
        point.y = blur.mPosition.y + view(2, 1) * blur.mDepthOffset;
        point.z = blur.mPosition.z + view(2, 2) * blur.mDepthOffset;
        point.w = 1.0f;

        sead::Vector4f clip;
        clip.x = transform(0, 0) * point.x + transform(0, 1) * point.y + transform(0, 2) * point.z +
                 transform(0, 3) * point.w;
        clip.y = transform(1, 0) * point.x + transform(1, 1) * point.y + transform(1, 2) * point.z +
                 transform(1, 3) * point.w;
        clip.z = transform(2, 0) * point.x + transform(2, 1) * point.y + transform(2, 2) * point.z +
                 transform(2, 3) * point.w;
        clip.w = transform(3, 0) * point.x + transform(3, 1) * point.y + transform(3, 2) * point.z +
                 transform(3, 3) * point.w;

        const f32 inv_w = 1.0f / clip.w;
        screen.mPosition.x = clip.x * inv_w;
        screen.mPosition.y = clip.y * inv_w;
        screen.mPosition.z = clip.z * inv_w;

        sead::Vector4f biased;
        biased.x = point.x + view(0, 0) * blur.mBias;
        biased.y = point.y + view(0, 1) * blur.mBias;
        biased.z = point.z + view(0, 2) * blur.mBias;
        biased.w = 1.0f;

        sead::Vector4f biased_clip;
        biased_clip.x = transform(0, 0) * biased.x + transform(0, 1) * biased.y +
                        transform(0, 2) * biased.z + transform(0, 3) * biased.w;
        biased_clip.y = transform(1, 0) * biased.x + transform(1, 1) * biased.y +
                        transform(1, 2) * biased.z + transform(1, 3) * biased.w;
        biased_clip.z = transform(2, 0) * biased.x + transform(2, 1) * biased.y +
                        transform(2, 2) * biased.z + transform(2, 3) * biased.w;
        biased_clip.w = transform(3, 0) * biased.x + transform(3, 1) * biased.y +
                        transform(3, 2) * biased.z + transform(3, 3) * biased.w;

        const f32 biased_inv_w = 1.0f / biased_clip.w;
        const f32 dx = screen.mPosition.x - biased_clip.x * biased_inv_w;
        const f32 dy = screen.mPosition.y - biased_clip.y * biased_inv_w;
        const f32 dz = screen.mPosition.z - biased_clip.z * biased_inv_w;
        screen.mBias = sead::Mathf::sqrt(dx * dx + dy * dy + dz * dz);

        mIndices[i] = i;
        if (!blur.mIsEnable)
            screen.mPosition.z = -1.0f;
    }

    // Sort the blur centers by depth, restarting the scan after every swap.
    s32 i = 0;
    bool swapped = false;
    while (true) {
        const s32 end = element_num - 1;
        while (i < end) {
            const s32 a = mIndices[i];
            const s32 b = mIndices[i + 1];
            if (a < b && mScreenParams[a].mPosition.z < mScreenParams[b].mPosition.z) {
                mIndices[i] = b;
                mIndices[i + 1] = a;
                i++;
                swapped = true;
                continue;
            }
            i++;
        }

        i = 0;
        if (!swapped)
            break;
        swapped = false;
    }

    if (shared_data.mFlags != 0) {
        mCenter.mPosition.x = shared_data.mInlineElement.mPosition.x +
                              view(2, 0) * shared_data.mInlineElement.mDepthOffset;
        mCenter.mPosition.y = shared_data.mInlineElement.mPosition.y +
                              view(2, 1) * shared_data.mInlineElement.mDepthOffset;
        mCenter.mPosition.z = shared_data.mInlineElement.mPosition.z +
                              view(2, 2) * shared_data.mInlineElement.mDepthOffset;
        mCenter.mBias = shared_data.mInlineElement.mBias;
        if (!shared_data.mInlineElement.mIsEnable)
            mCenter.mPosition.z = -1.0f;
    }
}

// NON_MATCHING: identical logic; the compiler lays the name and GPU address temporaries out
// differently.
void RadialBlur::Context::allocHalfBufferTexture(DrawContext* draw_context,
                                                 const TextureData& texture_data) const {
    if (mHalfBufferTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mHalfBufferTexture);
        mHalfBufferTexture = nullptr;
    }

    const u32 width = sead::Mathu::max(texture_data.getWidth(), 1) / 2;
    const u32 height = sead::Mathi::max(texture_data.getMinHeight_(), texture_data.getHeight()) / 2;

    mHalfBufferTexture = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, sead::SafeString("radial_blur_HalfBuffer"), texture_data.getTextureFormat(),
        width, height, 1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true,
        false);

    mHalfBufferAddr = static_cast<const TextureDataAccessor*>(mHalfBufferTexture)->mImageAddr;
}

// NON_MATCHING: identical logic; the compiler lays the temporaries out at different stack offsets
// and evaluates the texture lookups in a different order.
void RadialBlur::Context::updateHalfBuffer(DrawContext* draw_context, int,
                                           const SharedData& shared_data,
                                           const RenderBuffer& render_buffer,
                                           const TextureData& texture_data) const {
    const u32 width = sead::Mathu::max(texture_data.getWidth(), 1) / 2;
    const u32 height = sead::Mathi::max(texture_data.getMinHeight_(), texture_data.getHeight()) / 2;

    const auto& half_buffer = *static_cast<const TextureDataAccessor*>(mHalfBufferTexture);
    const auto& context_texture = *static_cast<const TextureDataAccessor*>(&mTextureData);
    if (sead::Mathu::max(mTextureData.getWidth(), 1) != width ||
        sead::Mathi::max(mTextureData.getMinHeight_(), mTextureData.getHeight()) !=
            static_cast<s32>(height) ||
        mTextureData.getTextureFormat() != texture_data.getTextureFormat() ||
        context_texture.mSurface.mAttribute != half_buffer.mSurface.mAttribute) {
        mTextureData.initialize_(TextureType::cTextureType_2D, texture_data.getTextureFormat(),
                                 width, height, 1, 1,
                                 static_cast<TextureAttribute>(half_buffer.mSurface.mAttribute),
                                 MultiSampleType(0), true);
    }
    mTextureData.setImagePtr(mHalfBufferAddr, 0);

    mRenderTargetColor.applyTextureData(mTextureData);

    const f32 width_f = static_cast<f32>(width);
    const f32 height_f = static_cast<f32>(height);
    mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width_f, height_f));
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);
    mRenderBuffer.bind(draw_context);

    mTextureSampler.applyTextureData(texture_data);
    mTextureSampler.mSamplerObject.mLodClampMin = 0.0f;
    mTextureSampler.mSamplerObject.mLodClampMax = 1.0f;
    mTextureSampler.mSamplerObject.mLodBias = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 0;
    mTextureSampler.setDirtyFlag(4);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    utl::ImageFilter2D::drawReduce(draw_context, mTextureSampler, viewport,
                                   utl::ImageFilter2D::ReduceScale::cReduceScale_1, 1.0f,
                                   sead::Vector2f::zero);

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; the compiler folds and schedules the projection, the render
// target copies and the uniform writes differently.
void RadialBlur::Context::drawToReduceTexture_(DrawContext* draw_context, int,
                                               const BlurParameter& blur,
                                               const SharedData& shared_data,
                                               const ScreenParameter& screen,
                                               const TextureData& texture_data) const {
    const u32 source_width = sead::Mathu::max(static_cast<u32>(texture_data.getWidth()), 1u);
    const u32 source_height =
        sead::Mathi::max(texture_data.getMinHeight_(), texture_data.getHeight());
    const auto& reduce_texture = *static_cast<const TextureDataAccessor*>(mReduceTexture);
    const u32 reduce_width = sead::Mathu::max(static_cast<u32>(mReduceTexture->getWidth()), 1u);
    const u32 reduce_height =
        sead::Mathi::max(mReduceTexture->getMinHeight_(), mReduceTexture->getHeight());

    const u32 width = sead::Mathu::max(
        sead::Mathu::min(static_cast<u32>(blur.mScale * static_cast<f32>(source_width)),
                         reduce_width),
        1u);
    const u32 height = sead::Mathu::max(
        sead::Mathu::min(static_cast<u32>(blur.mScale * static_cast<f32>(source_height)),
                         reduce_height),
        1u);

    const auto& context_texture = *static_cast<const TextureDataAccessor*>(&mTextureData);
    if (sead::Mathu::max(mTextureData.getWidth(), 1) != width ||
        sead::Mathi::max(mTextureData.getMinHeight_(), mTextureData.getHeight()) !=
            static_cast<s32>(height) ||
        mTextureData.getTextureFormat() != texture_data.getTextureFormat() ||
        context_texture.mSurface.mAttribute != reduce_texture.mSurface.mAttribute) {
        mTextureData.initialize_(TextureType::cTextureType_2D, texture_data.getTextureFormat(),
                                 width, height, 1, 1,
                                 static_cast<TextureAttribute>(reduce_texture.mSurface.mAttribute),
                                 MultiSampleType(0), true);
    }
    mTextureData.setImagePtr(mReduceAddr, 0);

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(119)->getVariation(
        blur.mIteration / 2 - 1);

    mRenderTargetColor.applyTextureData(mTextureData);

    const f32 width_f = static_cast<f32>(width);
    const f32 height_f = static_cast<f32>(height);
    mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width_f, height_f));
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);
    mRenderBuffer.bind(draw_context);

    if (sIsDebugClear)
        mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor, sead::Color4f::cBlack, 1.0f,
                            0);

    mTextureSampler.applyTextureData(texture_data);
    mTextureSampler.mSamplerObject.mLodClampMin = 0.0f;
    mTextureSampler.mSamplerObject.mLodClampMax = 1.0f;
    mTextureSampler.mSamplerObject.mLodBias = 0.0f;
    mTextureSampler.setDirtyFlag(8);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 0;
    mTextureSampler.setDirtyFlag(4);

    const f32 bias = 2.83f / height_f + screen.mBias;

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid()) {
        sead::Vector4f value = {screen.mPosition.x, screen.mPosition.y, screen.mPosition.z,
                                blur.mAttenuation};
        uniform->setUniformNVN(draw_context, 4, &value);
    }

    uniform = program->getUniform(0);
    if (uniform->isValid()) {
        sead::Vector2f value = {bias, width_f * bias / height_f};
        uniform->setUniformNVN(draw_context, 2, &value);
    }

    utl::VertexAttributeHolder::instance()->getCircleAttribute().activate(draw_context);
    mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    const IndexStream& index_stream = utl::PrimitiveShape::instance()->getCircleIdxStream(
        utl::PrimitiveShape::Quality::High, utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        nvnCommandBufferDrawElements(
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
            index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
            index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
    }

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; the compiler schedules the uniform writes and the draw call
// differently.
void RadialBlur::Context::drawToRenderBuffer_(DrawContext* draw_context, int,
                                              const BlurParameter& blur,
                                              const SharedData& shared_data,
                                              const ScreenParameter& screen) const {
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(120)->getVariation(0);

    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 0;
    mTextureSampler.setDirtyFlag(4);
    mTextureSampler.applyTextureData(mTextureData);

    const f32 width_f =
        static_cast<f32>(sead::Mathu::max(static_cast<u32>(mTextureData.getWidth()), 1u));
    const f32 height_f =
        static_cast<f32>(sead::Mathi::max(mTextureData.getMinHeight_(), mTextureData.getHeight()));

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid()) {
        sead::Vector4f value = {screen.mPosition.x, screen.mPosition.y, screen.mPosition.z,
                                blur.mAttenuation};
        uniform->setUniformNVN(draw_context, 4, &value);
    }

    uniform = program->getUniform(0);
    if (uniform->isValid()) {
        sead::Vector2f value = {screen.mBias, width_f * screen.mBias / height_f};
        uniform->setUniformNVN(draw_context, 2, &value);
    }

    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 16, &blur.mValues[0]);

    shared_data.mVertexAttribute.activate(draw_context);
    mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    const IndexStream& index_stream = shared_data.mIndexStream;
    if (index_stream.getNumIndices() != 0) {
        nvnCommandBufferDrawElements(
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
            index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
            index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

// NON_MATCHING: identical logic; the compiler evaluates the blend target stores and the grouped
// blur centers differently.
void RadialBlur::Context::draw(DrawContext* draw_context, int view_index,
                               const SharedData& shared_data, const RenderBuffer& render_buffer,
                               const TextureData& texture_data) const {
    sead::Viewport viewport(render_buffer);

    for (s32 i = 0; i < shared_data.mUsedNum; i++) {
        const s32 index = mIndices[i];
        const BlurParameter& blur = shared_data.mElements[index];
        const ScreenParameter& screen = mScreenParams[index];

        if ((shared_data.mVisibility[index] & (1u << view_index)) == 0)
            continue;
        if (screen.mPosition.z < -1.0f || screen.mPosition.z > 1.0f)
            continue;

        {
            sead::GraphicsContext graphics_context;
            graphics_context.setDepthTestEnable(false);
            graphics_context.setDepthWriteEnable(false);
            graphics_context.setBlendEnable(0, false);
            graphics_context.apply(draw_context);
        }

        drawToReduceTexture_(draw_context, view_index, blur, shared_data, screen, texture_data);

        viewport.apply(draw_context, render_buffer);
        render_buffer.bind(draw_context);

        {
            sead::GraphicsContext graphics_context;
            graphics_context.setBlendEnable(0, blur.mIsUseColor);
            gsys::GraphicsContextFields::BlendTarget& target =
                reinterpret_cast<gsys::GraphicsContextFields*>(&graphics_context)->mBlendTargets[0];
            target.sourceColorFactor = static_cast<sead::Graphics::BlendFactor>(blur.mDivideNum);
            target.sourceAlphaFactor = static_cast<sead::Graphics::BlendFactor>(blur.mDivideNum);
            target.destinationColorFactor =
                static_cast<sead::Graphics::BlendFactor>(blur.mSampleNum);
            target.destinationAlphaFactor =
                static_cast<sead::Graphics::BlendFactor>(blur.mSampleNum);
            target.colorEquation = static_cast<sead::Graphics::BlendEquation>(blur.mMode);
            target.alphaEquation = static_cast<sead::Graphics::BlendEquation>(blur.mMode);
            graphics_context.setDepthTestEnable(blur.mIsEnable);
            graphics_context.setDepthWriteEnable(false);
            graphics_context.apply(draw_context);
        }

        drawToRenderBuffer_(draw_context, view_index, blur, shared_data, screen);
    }
}

// NON_MATCHING: identical logic; the compiler schedules the grouped blur center and the blend
// target stores differently.
void RadialBlur::Context::draw2D(DrawContext* draw_context, int view_index,
                                 const SharedData& shared_data, const RenderBuffer& render_buffer,
                                 const TextureData& texture_data) const {
    sead::Viewport viewport(render_buffer);

    if ((shared_data.mFlags & (1u << view_index)) == 0)
        return;

    const BlurParameter& blur = shared_data.mInlineElement;
    const ScreenParameter& screen = mCenter;

    {
        sead::GraphicsContext graphics_context;
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setBlendEnable(0, false);
        graphics_context.apply(draw_context);
    }

    drawToReduceTexture_(draw_context, view_index, blur, shared_data, screen, texture_data);

    viewport.apply(draw_context, render_buffer);
    render_buffer.bind(draw_context);

    {
        sead::GraphicsContext graphics_context;
        graphics_context.setBlendEnable(0, blur.mIsUseColor);
        gsys::GraphicsContextFields::BlendTarget& target =
            reinterpret_cast<gsys::GraphicsContextFields*>(&graphics_context)->mBlendTargets[0];
        target.sourceColorFactor = static_cast<sead::Graphics::BlendFactor>(blur.mDivideNum);
        target.sourceAlphaFactor = static_cast<sead::Graphics::BlendFactor>(blur.mDivideNum);
        target.destinationColorFactor = static_cast<sead::Graphics::BlendFactor>(blur.mSampleNum);
        target.destinationAlphaFactor = static_cast<sead::Graphics::BlendFactor>(blur.mSampleNum);
        target.colorEquation = static_cast<sead::Graphics::BlendEquation>(blur.mMode);
        target.alphaEquation = static_cast<sead::Graphics::BlendEquation>(blur.mMode);
        graphics_context.setDepthTestEnable(blur.mIsEnable);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.apply(draw_context);
    }

    drawToRenderBuffer_(draw_context, view_index, blur, shared_data, screen);
}

}  // namespace agl::fx
