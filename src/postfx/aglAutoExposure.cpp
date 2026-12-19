#include "postfx/aglAutoExposure.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglDrawContext.h"
#include "common/aglGraphicsContextFields.h"
#include "common/aglShaderProgram.h"
#include "common/aglUniformLocation.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

namespace {

/// The "auto_exposure" program; its variations select the histogram accumulation, the histogram
/// calculation and the simple accumulation.
constexpr s32 cAutoExposureProgramIndex = 129;

/// The index stream of the quad triangle the histogram passes are drawn over.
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

AutoExposure::Context::Context() {}

AutoExposure::Context::~Context() {}

AutoExposure::AutoExposure()
    : utl::IParameterIO("aglatex", 0), mContextNum(0), mContexts(nullptr), mFlags(0),
      mIsEnable(true, "IsEnable", "有効", &mParamObj),
      mBlendRateUp(0.15f, "BlendRateUp", "明順応速度", &mParamObj),
      mBlendRateDown(0.025f, "BlendRateDown", "暗順応速度", &mParamObj),
      mExposureMid(0.18f, "ExposureMid", "基準値", &mParamObj),
      mRangeMin(0.0f, "RangeMin", "暗くする倍率下限", &mParamObj),
      mRangeMax(10.0f, "RangeMax", "明るくする倍率上限", &mParamObj),
      mVertexOffsetX(0.0f, "VertexOffsetX", "サンプル点オフセットX", &mParamObj),
      mVertexOffsetY(0.0f, "VertexOffsetY", "サンプル点オフセットY", &mParamObj),
      mVertexScaleX(1.0f, "VertexScaleX", "サンプル点スケールX", &mParamObj),
      mVertexScaleY(1.0f, "VertexScaleY", "サンプル点スケールY", &mParamObj),
      mExposureRateScale(2.0f), mRangeScale(1.0f), mRangeMaxValue(10.0f), mRangeMinValue(0.0f) {
    addObj(&mParamObj, "AutoExposure");
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mIsEnable = true;
}

// NON_MATCHING: identical logic; the compiler strength-reduces the context loop differently: the
// original walks a running pointer with a decrementing trip count, this build uses a scaled index
// and reloads the count. The freed GPU memory blocks and destroyed contexts are the same.
AutoExposure::~AutoExposure() {
    const s32 context_num = mContextNum;
    Context* context = mContexts;
    for (s32 i = 0; i < context_num; ++i, ++context) {
        context->mResultBuffers[0].mImageAddr.deleteGPUMemBlock();
        context->mResultBuffers[1].mImageAddr.deleteGPUMemBlock();
        context->mResultBuffers[2].mImageAddr.deleteGPUMemBlock();
        context->mResultBuffers[3].mImageAddr.deleteGPUMemBlock();
    }

    if (mContexts != nullptr) {
        delete[] mContexts;
        mContexts = nullptr;
        mContextNum = 0;
    }
}

// NON_MATCHING: identical logic; the same contexts and histogram geometry are allocated, created
// and set up in the same order, only the compiler strength-reduces the per-context loop
// differently (decrementing trip count instead of an incrementing index).
void AutoExposure::initialize(s32 context_num, sead::Heap* heap) {
    if (context_num > 0) {
        Context* contexts = new (heap, 8, std::nothrow) Context[context_num];
        if (contexts) {
            mContextNum = context_num;
            mContexts = contexts;
        }
    }

    const s32 num_contexts = mContextNum;
    Context* context = mContexts;
    for (s32 i = 0; i < num_contexts; ++i, ++context) {
        const TextureFormat format = TextureFormat::cTextureFormat_R32_G32_B32_A32_float;
        context->mResultBuffers[0].Create(heap, 1, 1, format);
        context->mResultBuffers[1].Create(heap, 1, 1, format);
        context->mResultBuffers[2].Create(heap, 0x80, 1, format);
        context->mResultBuffers[3].Create(heap, 0x80, 0x80, format);
        context->mReadIndex = 0;
        context->mWriteIndex = 1;
        context->mNeedsSwap = false;
    }

    mDebugTexturePage.setUp(context_num, "AutoExposure", heap);

    mVtxStream.mVertexNum = 0x800;
    mVtxStream.mVertexMemBlock.allocBuffer_(0x800 * sizeof(AutoExposureVtx), heap, 8,
                                            MemoryAttribute::Default);
    GPUMemAddr<AutoExposureVtx> vertex_addr(mVtxStream.mVertexMemBlock, 0);
    mVtxStream.mIndexMemBlock.allocBuffer_(mVtxStream.mVertexNum * sizeof(u16), heap, 8,
                                           MemoryAttribute::Default);
    GPUMemAddr<u16> index_addr(mVtxStream.mIndexMemBlock, 0);
    mVtxStream.mVertexAttribute.create(1, heap);
    mVtxStream.create(mVtxStream.mVertexNum);
}

// NON_MATCHING: identical swapping logic; the compiler only strength-reduces the context loop
// differently (decrementing trip count with a 64-bit counter instead of an incrementing one).
void AutoExposure::calc() {
    const s32 context_num = mContextNum;
    Context* context = mContexts;
    for (s32 i = 0; i < context_num; ++i, ++context) {
        if (context->mNeedsSwap) {
            context->mReadIndex = context->mWriteIndex;
            context->mWriteIndex = 1 - context->mWriteIndex;
            context->mNeedsSwap = false;
        }
    }
}

void AutoExposure::calcGPU() const {}

// NON_MATCHING: identical logic; the compiler keeps the temporary GPUMemAddrBase and the
// GPUMemVoidAddr argument of TextureData::setImagePtr in separate stack slots (one slot larger
// frame), loads the storage size and alignment into the opposite registers, and schedules the
// RenderBuffer field stores differently.
void AutoExposure::ResultBuffer::Create(sead::Heap* heap, s32 width, s32 height,
                                        TextureFormat format) {
    mWidth = width;
    mHeight = height;

    mTextureData.initialize_(TextureType::cTextureType_2D, format, width, height, 1, 1,
                             TextureAttribute(), MultiSampleType(0), true);

    const TextureDataAccessor* texture = static_cast<const TextureDataAccessor*>(&mTextureData);
    const u32 storage_size = texture->mSurface.mStorageSize;
    const u32 alignment = texture->mSurface.mAlignment;
    GPUMemBlock<u8>* memBlock = new (heap, 8) GPUMemBlock<u8>;
    memBlock->allocBuffer_(storage_size, heap, alignment, MemoryAttribute::Default);

    GPUMemAddrBase addr(*memBlock, 0);
    mImageAddr = addr;
    mTextureData.setImagePtr(mImageAddr.getVoidAddr(), 0);

    mRenderTargetColor.applyTextureData(mTextureData);

    mRenderBuffer.setVirtualSize(sead::Vector2f(mWidth, mHeight));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, mWidth, mHeight));
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    mRenderBuffer.setRenderTargetDepth(nullptr);

    mTextureSampler.applyTextureData(mTextureData);
}

// NON_MATCHING: identical logic; the compiler evaluates the two operands of the inlined
// NVNtexture_::operator= in the opposite order and schedules the RenderBuffer field stores
// differently.
void AutoExposure::ResultBuffer::Bind(DrawContext* draw_context) {
    mRenderTargetColor.applyTextureData(mTextureData);

    mRenderBuffer.setVirtualSize(sead::Vector2f(mWidth, mHeight));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, mWidth, mHeight));
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    mRenderBuffer.setRenderTargetDepth(nullptr);

    mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

// NON_MATCHING: the same uniforms are filled and set behind the same validity checks; the compiler
// only coalesces two adjacent component stores into a paired store and schedules the reciprocal of
// the rate scale earlier.
void AutoExposure::setCommonShaderParam(DrawContext* draw_context,
                                        const ShaderProgram* program) const {
    const sead::Vector4f exposure_param(mExposureMid.ref(), mBlendRateUp.ref(),
                                        1.0f / mExposureRateScale, mBlendRateDown.ref());
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &exposure_param);

    const sead::Vector4f vertex_param(mVertexOffsetX.ref(), mVertexOffsetY.ref(),
                                      mVertexScaleX.ref(), mVertexScaleY.ref());
    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &vertex_param);

    const sead::Vector4f range_param(mRangeMaxValue, mRangeMinValue, mRangeScale,
                                     1.0f / mRangeScale);
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &range_param);

    const sead::Vector4f limit_param(mRangeMax.ref(), mRangeMin.ref(), 0.0f, 0.0f);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &limit_param);
}

// NON_MATCHING: the same three passes are run with the same arguments in the same order and the
// same view is marked dirty; only register allocation differs.
void AutoExposure::draw(DrawContext* draw_context, s32 view_index,
                        const RenderBuffer& render_buffer, const TextureData* texture_data) const {
    if (!mIsEnable.ref())
        return;

    Context& context = getContext_(view_index);

    drawHistogram(draw_context, view_index, render_buffer, texture_data);
    drawHistogramCalc(draw_context, view_index, render_buffer,
                      &context.mResultBuffers[2].mTextureData);
    drawSimple(draw_context, view_index, render_buffer, texture_data);

    context.mNeedsSwap = true;
}

// NON_MATCHING: the same render target is bound, cleared and drawn with the same program, samplers,
// uniforms, point size and geometry in the same order; only register allocation, the scheduling of
// the color constant and of the program validation differ.
void AutoExposure::drawHistogram(DrawContext* draw_context, s32 view_index,
                                 const RenderBuffer& render_buffer,
                                 const TextureData* texture_data) const {
    if (!mIsEnable.ref())
        return;
    if ((mFlags & cFlagSimple) != 0)
        return;

    Context& context = getContext_(view_index);
    ResultBuffer& result_buffer = context.mResultBuffers[2];
    result_buffer.Bind(draw_context);
    result_buffer.mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor,
                                      sead::Color4f(0.0f, 0.0f, 0.0f, 1.0f), 1.0f, 0);

    sead::GraphicsContext graphics_context;
    GraphicsContextFields& fields = *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, true);
    fields.mBlendTargets[0].sourceColorFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_ALPHA);
    fields.mBlendTargets[0].sourceAlphaFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_ALPHA);
    fields.mBlendTargets[0].destinationColorFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE);
    fields.mBlendTargets[0].destinationAlphaFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE);
    fields.mBlendTargets[0].colorEquation =
        static_cast<sead::Graphics::BlendEquation>(NVN_BLEND_EQUATION_ADD);
    fields.mBlendTargets[0].alphaEquation =
        static_cast<sead::Graphics::BlendEquation>(NVN_BLEND_EQUATION_ADD);
    graphics_context.apply(draw_context);

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cAutoExposureProgramIndex)
                                 ->getVariation(1);
    program->activate(draw_context, true);
    setCommonShaderParam(draw_context, program);

    context.mTextureSampler0.applyTextureData(
        texture_data != nullptr ? *texture_data : *render_buffer.getRenderTargetColor(0));

    program->validate_();
    context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);

    program->validate_();
    context.mResultBuffers[context.mReadIndex].mTextureSampler.activate(
        draw_context, program->getSamplerLocation(1), -1, false);

    driver::GraphicsDriverMgr::instance()->setPointSize(draw_context, 1.0f);

    mVtxStream.mVertexAttribute.activate(draw_context);
    drawIndexStream(draw_context, mVtxStream.mIndexStream);

    result_buffer.mRenderTargetColor.invalidateGPUCache(draw_context);
    result_buffer.mTextureSampler.applyTextureData(result_buffer.mTextureData);
}

// NON_MATCHING: the same render targets are bound and cleared, and the same program, samplers,
// uniforms and geometry are used in the same order; only register allocation and instruction
// scheduling differ.
void AutoExposure::drawHistogramCalc(DrawContext* draw_context, s32 view_index,
                                     const RenderBuffer& render_buffer,
                                     const TextureData* texture_data) const {
    if (!mIsEnable.ref())
        return;
    if ((mFlags & cFlagSimple) != 0)
        return;

    Context& context = getContext_(view_index);
    if ((mFlags & (cFlagHistogramBound | cFlagHistogramReset)) != cFlagHistogramBound) {
        mFlags |= cFlagHistogramBound;

        ResultBuffer& read_buffer = context.mResultBuffers[context.mReadIndex];
        read_buffer.Bind(draw_context);
        read_buffer.mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor,
                                        sead::Color4f(0.5f, 0.5f, 0.5f, 0.5f), 1.0f, 0);
        context.mResultBuffers[context.mWriteIndex].Bind(draw_context);
    }

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cAutoExposureProgramIndex)
                                 ->getVariation(2);
    program->activate(draw_context, true);
    setCommonShaderParam(draw_context, program);

    context.mTextureSampler1.mSamplerObject.mMagFilter = 0;
    context.mTextureSampler1.setDirtyFlag(4);
    context.mTextureSampler1.mSamplerObject.mMinFilter = 0;
    context.mTextureSampler1.setDirtyFlag(4);
    context.mTextureSampler1.applyTextureData(*texture_data);

    program->validate_();
    context.mTextureSampler1.activate(draw_context, program->getSamplerLocation(0), -1, false);

    program->validate_();
    context.mResultBuffers[context.mReadIndex].mTextureSampler.activate(
        draw_context, program->getSamplerLocation(1), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, getQuadTriangleIndexStream());

    ResultBuffer& write_buffer = context.mResultBuffers[context.mWriteIndex];
    write_buffer.mRenderTargetColor.invalidateGPUCache(draw_context);
    write_buffer.mTextureSampler.applyTextureData(write_buffer.mTextureData);
}

// NON_MATCHING: the same render targets are bound and cleared, and the same program, samplers,
// uniforms and geometry are used in the same order; only register allocation and instruction
// scheduling differ.
void AutoExposure::drawSimple(DrawContext* draw_context, s32 view_index,
                              const RenderBuffer& render_buffer,
                              const TextureData* texture_data) const {
    if (!mIsEnable.ref())
        return;
    if ((mFlags & cFlagSimple) == 0)
        return;

    Context& context = getContext_(view_index);
    if ((mFlags & (cFlagHistogramBound | cFlagHistogramReset)) != cFlagHistogramBound) {
        mFlags |= cFlagHistogramBound;

        ResultBuffer& read_buffer = context.mResultBuffers[context.mReadIndex];
        read_buffer.Bind(draw_context);
        read_buffer.mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor,
                                        sead::Color4f(0.5f, 0.5f, 0.5f, 0.5f), 1.0f, 0);
        context.mResultBuffers[context.mWriteIndex].Bind(draw_context);
    }

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cAutoExposureProgramIndex)
                                 ->getVariation(0);
    program->activate(draw_context, true);
    setCommonShaderParam(draw_context, program);

    context.mTextureSampler0.applyTextureData(
        texture_data != nullptr ? *texture_data : *render_buffer.getRenderTargetColor(0));

    program->validate_();
    context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);

    program->validate_();
    context.mResultBuffers[context.mReadIndex].mTextureSampler.activate(
        draw_context, program->getSamplerLocation(1), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, getQuadTriangleIndexStream());

    ResultBuffer& write_buffer = context.mResultBuffers[context.mWriteIndex];
    write_buffer.mRenderTargetColor.invalidateGPUCache(draw_context);
    write_buffer.mTextureSampler.applyTextureData(write_buffer.mTextureData);
}

void AutoExposure::drawDebug(DrawContext* draw_context, s32 view_index,
                             const RenderBuffer& render_buffer,
                             const TextureData* texture_data) const {
    if (!mIsEnable.ref())
        return;

    drawHistogramDebugVertex(draw_context, view_index, render_buffer, texture_data);
    drawHistogramDebug(draw_context, view_index);
}

// NON_MATCHING: identical logic and call sequence; the compiler assigns the context and sampler
// pointers to different registers and schedules the second validate_() call before the ping-pong
// index is read.
void AutoExposure::drawHistogramDebugVertex(DrawContext* draw_context, s32 view_index,
                                            const RenderBuffer& render_buffer,
                                            const TextureData* texture_data) const {
    if (!mIsEnable.ref())
        return;
    if ((mFlags & cFlagHistogramDebugVertex) == 0)
        return;

    Context& context = getContext_(view_index);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cAutoExposureProgramIndex)
                                 ->getVariation(4);
    program->activate(draw_context, true);
    setCommonShaderParam(draw_context, program);

    context.mTextureSampler0.applyTextureData(
        texture_data != nullptr ? *texture_data : *render_buffer.getRenderTargetColor(0));

    program->validate_();
    context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);

    program->validate_();
    context.mResultBuffers[context.mReadIndex].mTextureSampler.activate(
        draw_context, program->getSamplerLocation(1), -1, false);

    driver::GraphicsDriverMgr::instance()->setPointSize(draw_context, 2.0f);

    mVtxStream.mVertexAttribute.activate(draw_context);
    drawIndexStream(draw_context, mVtxStream.mIndexStream);

    ResultBuffer& result_buffer = context.mResultBuffers[2];
    result_buffer.mRenderTargetColor.invalidateGPUCache(draw_context);
    result_buffer.mTextureSampler.applyTextureData(result_buffer.mTextureData);
}

// NON_MATCHING: identical logic and call sequence; the compiler interleaves the context selection
// with the shader-holder singleton lookup, assigns the temporaries to different registers and
// schedules the second validate_() call before the ping-pong index is read.
void AutoExposure::drawHistogramDebug(DrawContext* draw_context, s32 view_index) const {
    if (!mIsEnable.ref())
        return;
    if (!mDebugTexturePage.isAllocated())
        return;

    Context& context = getContext_(view_index);

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cAutoExposureProgramIndex)
                                 ->getVariation(3);

    ResultBuffer& result_buffer = context.mResultBuffers[3];
    result_buffer.Bind(draw_context);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    program->activate(draw_context, true);
    setCommonShaderParam(draw_context, program);

    context.mTextureSampler0.applyTextureData(context.mResultBuffers[2].mTextureData);

    program->validate_();
    context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);

    program->validate_();
    context.mResultBuffers[context.mWriteIndex].mTextureSampler.activate(
        draw_context, program->getSamplerLocation(1), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, getQuadTriangleIndexStream());

    result_buffer.mRenderTargetColor.invalidateGPUCache(draw_context);
    result_buffer.mTextureSampler.applyTextureData(result_buffer.mTextureData);
}

}  // namespace agl::pfx
