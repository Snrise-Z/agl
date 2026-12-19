#include "postfx/aglGlareFilter.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglDrawContext.h"
#include "common/aglGraphicsContextFields.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDevTools.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglParameterObj.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

static_assert(sizeof(agl::cull::ViewFrustumCulling) == 0x238, "vfc");
static_assert(sizeof(agl::pfx::GlareFilter::Tex) == 0x518, "tex");
namespace agl::pfx {

namespace {

/// The indices of the shader programs the glare passes draw with.
const s32 cSeedProgramIndex = 135;
const s32 cBlurProgramIndex = 136;
const s32 cDepthProgramIndex = 137;
const s32 cClearProgramIndex = 138;

/// The blur quality that is selected when the caller passes -1.
const s32 cBlurQualityNum = 3;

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

GlareFilterParameter::GlareFilterParameter() {}

GlareFilterParameter::~GlareFilterParameter() = default;

void GlareFilterParameter::initialize(utl::IParameterObj* param_obj, sead::Heap* heap) {
    mGlareType.init(0, "glare_type", "グレア模様の種類", param_obj);
    mIsReduceSeedRender.init(true, "is_reduce_seed_render", "種描画を縮小バッファでやる",
                             param_obj);
    mIsReduceMergeBuf.init(true, "is_reduce_merge_buf", "グレアバッファをさらに縮小でやる",
                           param_obj);
    mIsDepth16.init(true, "is_depth_16", "Depth16", param_obj);
    mMergeIdx.init(1, "merge_idx", "合成する縮小バッファ番号", param_obj);
    mSeedIdx.init(1, "seed_idx", "種描画縮小バッファ番号", param_obj);
    mIsEnableLag.init(false, "is_enable_lag", "残像有効", param_obj);
    mLagDamp.init(0.9f, "lag_damp", "残像の減衰", param_obj);
    mLagColor.init(sead::Color4f(1.0f, 0.9f, 0.8f, 1.0f), "lag_color", "残像の色", param_obj);
    mAnamorphicSpikeIdx.init(6, "anamorphic_spike_idx", "スミアの長さ番号", param_obj);
    mAnamorphicColor.init(sead::Color4f(0.93f, 0.91f, 0.96f, 1.0f), "anamorphic_color", "色",
                          param_obj);
}

void GlareFilter::calc() {}

void GlareFilter::calcGPU() const {}

// NON_MATCHING: the view mask test is folded into a single bitwise test of the mask and the
// selected view instead of testing the mask and the view separately, which saves one instruction;
// the behaviour is the same.
void GlareFilter::calcView(s32 view_index, const cull::ViewFrustumCulling& frustum) {
    if (!mEnable.ref())
        return;
    if (!isViewEnabled(view_index))
        return;

    Context& context = mContexts[view_index];
    static_cast<cull::ViewFrustumCulling&>(context) = frustum;
    context.mIsDirty = false;
}

GlareFilter::Context::Context() {}

GlareFilter::Context::~Context() {}

// NON_MATCHING: the same operations in the same order; only the order in which the compiler
// materialises the two arguments of the inlined NVNtexture_::operator= calls differs.
void GlareFilter::Tex::refer(DrawContext*, const TextureData* texture_data) const {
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

// NON_MATCHING: register allocation and instruction scheduling only; the same allocation call is
// made with the same arguments in the same order.
void GlareFilter::Tex::allocNext(DrawContext* draw_context) const {
    const TextureData* prev = mTextureData;
    mPrevTextureData = prev;

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    TextureData* texture;
    if (mIsReduce) {
        const u16 surface_width = prev->getWidth();
        const TextureFormat format = static_cast<TextureFormat>(
            static_cast<const TextureDataAccessor*>(prev)->mTextureFormat);
        const u32 width = surface_width > 1 ? surface_width : 1;
        const s32 min_height = prev->getMinHeight_();
        const u16 surface_height = prev->getHeight();
        const u32 height = min_height > surface_height ? min_height : surface_height;

        texture = allocator->allocWithoutContext(
            draw_context, sead::SafeString(mName), format, width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    } else {
        const u16 surface_width = prev->getWidth();
        const TextureFormat format = static_cast<TextureFormat>(
            static_cast<const TextureDataAccessor*>(prev)->mTextureFormat);
        const u32 width = surface_width > 1 ? surface_width : 1;
        const s32 min_height = prev->getMinHeight_();
        const u16 surface_height = prev->getHeight();
        const u32 height = min_height > surface_height ? min_height : surface_height;

        texture = allocator->alloc(
            draw_context, sead::SafeString(mName), format, width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    }

    mTextureData = nullptr;
    mIsValid = false;
    refer(draw_context, texture);
    mIsValid = true;
}

// NON_MATCHING: identical logic, call order and arguments. The compiler folds the view mask test
// into one bitwise test instead of testing the mask and the view separately (as in calcView),
// spills the buffer sizes the original keeps in registers, which makes the frame sixteen bytes
// larger, and applies the clear graphics context from four bytes further along because
// sead::GraphicsContext is modelled as 0x78 bytes in this tree while the original's is 0x74.
void GlareFilter::drawToGlareBuffer(DrawContext* draw_context, s32 view_index,
                                    const RenderBuffer& render_buffer, const sead::Viewport&,
                                    const TextureData* texture_data) const {
    if (!mEnable.ref())
        return;
    if (!isViewEnabled(view_index))
        return;

    const GlareFilterParameter* param = mContextParameters[view_index & mMask];
    const Context& context = mContexts[view_index];
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    // The glare buffers are sized after the mip level the color target that was drawn is read at.
    const RenderTargetColor* color_target = render_buffer.getRenderTargetColor(0);
    const u32 color_mip_level = color_target->getMipLevel();
    const s32 mip_width = color_target->getWidth() >> color_mip_level;
    const s32 mip_height = color_target->getHeight() >> color_mip_level;
    const s32 min_height = color_target->getMinHeight_();
    const u32 color_width = mip_width > 1 ? mip_width : 1;
    const u32 color_height = min_height > mip_height ? min_height : mip_height;

    // The seeds are drawn against the depth of the scene, or against a reduced copy of it when the
    // seed render is done in a smaller buffer.
    const RenderTargetDepth* depth_target = render_buffer.getRenderTargetDepth();

    u32 seed_width = color_width;
    u32 seed_height = color_height;

    if (param->mIsReduceSeedRender.ref()) {
        const s32 seed_index = param->mSeedIdx.ref();
        seed_width >>= seed_index;
        seed_height >>= seed_index;

        bool is_depth_given = false;
        if (texture_data != nullptr) {
            const u16 surface_width = texture_data->getWidth();
            const u16 surface_height = texture_data->getHeight();
            const s32 given_min_height = texture_data->getMinHeight_();
            const u32 width = surface_width > 1 ? surface_width : 1;
            const u32 height =
                given_min_height > surface_height ? given_min_height : surface_height;
            is_depth_given = width == seed_width && height == seed_height;
        }

        if (is_depth_given) {
            context.mTexMerge.refer(draw_context, texture_data);
        } else {
            context.mTexDepth.refer(draw_context, depth_target);
            context.mTexMerge.mName = "reduce depth";
            TextureData* reduced_depth = allocator->alloc(
                draw_context, sead::SafeString(context.mTexMerge.mName),
                param->mIsDepth16.ref() ? TextureFormat::cTextureFormat_Depth_16 :
                                          TextureFormat::cTextureFormat_Depth_32,
                seed_width, seed_height, 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
            context.mTexMerge.refer(draw_context, reduced_depth);
            context.mTexMerge.mIsValid = true;
            context.mTexMerge.mIsReduce = false;
            mDepthGraphicsContext.apply(draw_context);
            drawDepth_(draw_context, context.mTexMerge, context.mTexDepth);
        }

        depth_target = &context.mTexMerge.mRenderTargetDepth;
    }

    // The seed buffer is rendered against a copy of that depth target, so its own depth target is
    // only borrowed for the duration of the call.
    RenderTargetDepth seed_depth_target(*depth_target, depth_target->getMipLevel(),
                                        depth_target->getArraySlice());

    // The seed buffer keeps the seeds of the previous frame while the lag is enabled and they are
    // blurred into themselves before the new seeds are drawn.
    if (param->mIsEnableLag.ref()) {
        if (context.mTexSeed.mIsValid) {
            context.mTexSeed.mRenderBuffer.setRenderTargetDepth(&seed_depth_target);
            mClearGraphicsContext.apply(draw_context);
            drawBlur_(draw_context, context.mTexSeed, context.mTexSeed, 1.0f, 0, true,
                      param->mLagColor.ref() * param->mLagDamp.ref(), false);
        } else {
            context.mTexSeed.mName = "glare seed buffer";
            TextureData* seed = allocator->allocWithoutContext(
                draw_context, sead::SafeString(context.mTexSeed.mName),
                TextureFormat::cTextureFormat_R11_G11_B10_float, seed_width, seed_height, 1,
                nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
            context.mTexSeed.refer(draw_context, seed);
            context.mTexSeed.mRenderBuffer.bind(draw_context);
            context.mTexSeed.mIsValid = true;
            context.mTexSeed.mIsReduce = true;
            drawClear_(draw_context, context.mTexSeed, sead::Color4f::cBlack);
        }

        context.mTexSeed.mRenderBuffer.setRenderTargetDepth(&seed_depth_target);
        context.mTexSeed.mRenderBuffer.bind(draw_context);
    } else {
        if (context.mTexSeed.mIsValid)
            allocator->free(context.mTexSeed.mTextureData);
        context.mTexSeed.mTextureData = nullptr;
        context.mTexSeed.mIsValid = false;
        context.mTexSeed.mIsReduce = false;

        context.mTexSeed.mName = "glare seed buffer";
        TextureData* seed = allocator->alloc(
            draw_context, sead::SafeString(context.mTexSeed.mName),
            TextureFormat::cTextureFormat_R11_G11_B10_float, seed_width, seed_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        context.mTexSeed.refer(draw_context, seed);
        context.mTexSeed.mIsValid = true;
        context.mTexSeed.mIsReduce = false;
        context.mTexSeed.mRenderBuffer.setRenderTargetDepth(&seed_depth_target);
        context.mTexSeed.mRenderBuffer.bind(draw_context);
        drawClear_(draw_context, context.mTexSeed, sead::Color4f::cBlack);
    }

    drawSeed_(draw_context, view_index, context.mTexSeed);

    // The glare buffer is reduced by the merge index, and the anamorphic smear is drawn into a
    // buffer that is reduced once more. A reduction that leaves an empty buffer is dropped in
    // favour of the size of the seed buffer.
    const u32 merge_index = param->mMergeIdx.ref();
    u32 glare_width = color_width >> merge_index;
    u32 glare_height = color_height >> merge_index;
    if (param->mIsReduceMergeBuf.ref() && param->mGlareType.ref() == 0)
        glare_width = color_width >> (merge_index + 1);
    if (glare_width == 0 || glare_height == 0) {
        glare_width = seed_width;
        glare_height = seed_height;
    }

    context.mTexGlare.mName = "merge buffer";
    TextureData* merge_buffer = allocator->alloc(
        draw_context, sead::SafeString(context.mTexGlare.mName),
        TextureFormat::cTextureFormat_R11_G11_B10_float, glare_width, glare_height, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    context.mTexGlare.refer(draw_context, merge_buffer);
    context.mTexGlare.mIsValid = true;
    context.mTexGlare.mIsReduce = false;

    if (param->mGlareType.ref() == 0)
        drawAnamorphic_(draw_context, view_index, context, sead::Color4f::cWhite, true);

    // The seed buffer is kept for the next frame only while the lag is enabled; the buffers of the
    // reduced depth are temporary in either case.
    if (!param->mIsEnableLag.ref()) {
        if (context.mTexSeed.mIsValid)
            allocator->free(context.mTexSeed.mTextureData);
        context.mTexSeed.mTextureData = nullptr;
        context.mTexSeed.mIsValid = false;
        context.mTexSeed.mIsReduce = false;
    }

    if (context.mTexMerge.mIsValid)
        allocator->free(context.mTexMerge.mTextureData);
    context.mTexMerge.mTextureData = nullptr;
    context.mTexMerge.mIsValid = false;
    context.mTexMerge.mIsReduce = false;

    if (context.mTexDepth.mIsValid)
        allocator->free(context.mTexDepth.mTextureData);
    context.mTexDepth.mTextureData = nullptr;
    context.mTexDepth.mIsValid = false;
    context.mTexDepth.mIsReduce = false;
}

// NON_MATCHING: identical logic, call order and arguments. The compiler spills the shader scale to
// the stack instead of keeping it in a callee-saved floating point register, which moves the local
// sampler copy and makes the frame sixteen bytes larger, copies the surface and the two format
// bytes of the sampler's texture description in two steps where the original copies them in one,
// brings the dirty flag word of the sampler copy over from the source where the original clears it
// (both are set to all ones before the copy is used) and tests the two boolean variation switches
// with the branch polarity swapped.
void GlareFilter::drawBlur_(DrawContext* draw_context, const Tex& dst, const Tex& src, f32 scale,
                            s32 quality, bool macro0_off, const sead::Color4f& color,
                            bool macro3_on) const {
    // The source sampler is forced to update every one of its registers, so a copy is taken
    // before the texture of src is replaced when dst and src are the same buffer.
    TextureSampler sampler = src.mTextureSampler;
    sampler.setDirtyFlag(0x7fffffff);

    const s32 quality_index = quality == -1 ? cBlurQualityNum : quality;

    if (&dst == &src)
        src.allocNext(draw_context);

    dst.mRenderBuffer.bind(draw_context);
    dst.mViewport.apply(draw_context, dst.mRenderBuffer);

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cBlurProgramIndex);
    s32 variation = program->getVariationMacros()[1].mVariationNum * quality_index;
    if (!macro0_off)
        variation += program->getVariationMacros()[0].mVariationNum;
    if (!(color == sead::Color4f::cWhite))
        variation += program->getVariationMacros()[2].mVariationNum;
    if (macro3_on)
        variation += program->getVariationMacros()[3].mVariationNum;
    program = program->getVariation(variation);
    program->activate(draw_context, true);

    const sead::Vector2f texel_size(1.0f / static_cast<f32>(src.mWidth),
                                    1.0f / static_cast<f32>(src.mHeight));
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &scale);

    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &color);

    sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    dst.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

    // The texture that was allocated for the previous content of the buffer is not needed any
    // more once the copy of the sampler that still holds it is released.
    if (&dst == &src) {
        if (src.mPrevTextureData != nullptr)
            utl::DynamicTextureAllocator::instance()->free(src.mPrevTextureData);
        src.mPrevTextureData = nullptr;
    }
}

void GlareFilter::releaseGlareBuffer(s32 view_index) const {
    const Tex& glare = mContexts[view_index].mTexGlare;

    if (glare.mIsValid)
        utl::DynamicTextureAllocator::instance()->free(glare.mTextureData);

    glare.mTextureData = nullptr;
    glare.mIsValid = false;
    glare.mIsReduce = false;
}

void GlareFilter::drawDepth_(DrawContext* draw_context, const Tex& dst, const Tex& src) const {
    dst.mRenderBuffer.bind(draw_context);
    dst.mViewport.apply(draw_context, dst.mRenderBuffer);

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cDepthProgramIndex);
    program->activate(draw_context, true);
    src.mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const IndexStream& index_stream =
        utl::PrimitiveShape::instance()->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
    drawIndexStream(draw_context, index_stream);

    dst.mRenderBuffer.getRenderTargetDepth()->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic; every instruction matches except the one that applies the clear
// graphics context, whose offset is 0x474 instead of 0x470 because sead::GraphicsContext is
// modelled as 0x78 bytes in this tree while the original's is 0x74.
void GlareFilter::drawClear_(DrawContext* draw_context, const Tex& tex,
                             const sead::Color4f& color) const {
    tex.mRenderBuffer.bind(draw_context);
    tex.mViewport.apply(draw_context, tex.mRenderBuffer);
    mClearGraphicsContext.apply(draw_context);

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(cClearProgramIndex);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &color);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    tex.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic, call order and arguments. The compiler compares the seed index
// against the glare count as a 32-bit value where the original widens both, writes the two blend
// equation bytes of the graphics context as one halfword store, keeps the address temporary of the
// uniform block and the spilled parameter object in different stack slots, which makes the frame
// sixteen bytes larger, loads the uniform block location later and allocates the loop registers
// differently.
void GlareFilter::drawSeed_(DrawContext* draw_context, s32 view_index, const Tex& tex) const {
    tex.mRenderBuffer.bind(draw_context);
    tex.mViewport.apply(draw_context, tex.mRenderBuffer);

    // The seeds are accumulated additively against the depth of the scene, which they do not
    // write to.
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, true);
    GraphicsContextFields::BlendTarget& target =
        reinterpret_cast<GraphicsContextFields*>(&graphics_context)->mBlendTargets[0];
    target.sourceColorFactor = static_cast<sead::Graphics::BlendFactor>(2);
    target.sourceAlphaFactor = static_cast<sead::Graphics::BlendFactor>(2);
    target.destinationColorFactor = static_cast<sead::Graphics::BlendFactor>(2);
    target.destinationAlphaFactor = static_cast<sead::Graphics::BlendFactor>(2);
    target.colorEquation = static_cast<sead::Graphics::BlendEquation>(1);
    target.alphaEquation = static_cast<sead::Graphics::BlendEquation>(1);
    graphics_context.apply(draw_context);

    // The seeds that are drawn as a quad use the quad shader variation and the quad attribute.
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cSeedProgramIndex)->getVariation(1);
    program->activate(draw_context, true);
    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const GlareSeed* seed = mSeeds.getBufferPtr();
    for (s32 i = 0, seed_num = mSeeds.size(); i < seed_num; i++, seed++) {
        if (i >= mGlareNum)
            break;

        if (seed->mGlareShape != 0)
            continue;

        const UniformBlock& block = seed->mUniformBlocks[view_index];
        const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                         block.mViewIndex * block.mViewStride * block.mStride;
        block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                         program->getUniformBlockLocation(0), 0, block.mSize);

        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
    }

    // The seeds that are drawn as a sphere use the sphere shader variation and attribute.
    program =
        detail::ShaderHolder::instance()->getShaderProgram(cSeedProgramIndex)->getVariation(0);
    program->activate(draw_context, true);
    utl::VertexAttributeHolder::instance()->getSpherePositionAttribute().activate(draw_context);

    seed = mSeeds.getBufferPtr();
    for (s32 i = 0, seed_num = mSeeds.size(); i < seed_num; i++, seed++) {
        if (i >= mGlareNum)
            break;

        if (seed->mGlareShape != 1)
            continue;

        const UniformBlock& block = seed->mUniformBlocks[view_index];
        const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                         block.mViewIndex * block.mViewStride * block.mStride;
        block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                         program->getUniformBlockLocation(0), 0, block.mSize);

        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getSphereIdxStream(
                                          utl::PrimitiveShape::Quality::Middle,
                                          utl::PrimitiveShape::DrawType::Solid));
    }

    tex.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

// NON_MATCHING: identical logic, call order and arguments. The compiler lays out the loop
// counters and the live colour and seed values differently, keeps fewer floating point temporaries
// across the powf calls (so the frame is smaller) and splices the release of the reduced buffers
// together with the early exit instead of keeping it as a separate block.
void GlareFilter::drawAnamorphic_(DrawContext* draw_context, s32 view_index, const Context& context,
                                  const sead::Color4f& color,
                                  bool use_clear_graphics_context) const {
    const GlareFilterParameter* param = mContextParameters[view_index & mMask];
    const s32 spike_idx = param->mAnamorphicSpikeIdx.ref();

    // The anamorphic smear is composed from progressively halved copies of the seed buffer: every
    // level is half the size of the previous one.
    const u32 seed_height = context.mTexSeed.mHeight;
    s32 reduce_num = 1;
    if (seed_height != 0) {
        u32 width = context.mTexSeed.mWidth >> 1;
        for (; width != 0; reduce_num++) {
            if (reduce_num >= context.mAnamorphicTex.size())
                break;
            const Tex& reduce = context.mAnamorphicTex[reduce_num];
            reduce.mName = "reduce";
            TextureData* texture = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, sead::SafeString(reduce.mName),
                TextureFormat::cTextureFormat_R11_G11_B10_float, width, seed_height, 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
            reduce.refer(draw_context, texture);
            reduce.mIsValid = true;
            reduce.mIsReduce = false;
            width >>= 1;
        }
    }

    const s32 first = reduce_num > 1 ? 1 : 0;
    const s32 last = sead::Mathi::min(spike_idx, reduce_num - 1);

    mClearGraphicsContext.apply(draw_context);
    if (first > last) {
        mClearGraphicsContext.apply(draw_context);
    } else {
        // Blur the seed into the glare buffer and every reduced level into the next one.
        for (s32 level = first; level <= last; level++) {
            const Tex* src;
            const Tex* dst;
            if (level == first) {
                src = &context.mTexSeed;
                dst = param->mIsReduceMergeBuf.ref() ? &context.mTexGlare :
                                                       &context.mAnamorphicTex[first];
            } else {
                src = (level == first + 1 && param->mIsReduceMergeBuf.ref()) ?
                          &context.mTexGlare :
                          &context.mAnamorphicTex[level - 1];
                dst = &context.mAnamorphicTex[level];
            }
            drawBlur_(draw_context, *dst, *src, 1.0f, -1, true, sead::Color4f::cWhite, false);
            // The debug name of the level; it is not observed by anything else here.
            sead::FormatFixedSafeString<256> name("reduce_%d", level);
        }

        mClearGraphicsContext.apply(draw_context);

        // Blur every reduced level into itself once more.
        for (s32 level = first; level <= last; level++) {
            if (level == first && param->mIsReduceMergeBuf.ref()) {
                drawBlur_(draw_context, context.mTexGlare, context.mTexGlare, 1.0f, 1, true,
                          sead::Color4f::cWhite, false);
            } else {
                const Tex& tex = context.mAnamorphicTex[level];
                drawBlur_(draw_context, tex, tex, 1.0f, 2, true, sead::Color4f::cWhite, false);
            }
        }

        if (first <= last) {
            // Blend the levels back down one into another, tinting them with the anamorphic
            // colour so that the streak fades out towards its end.
            const s32 index_offset = reduce_num > 1 ? 3 : 2;
            for (s32 level = last; level >= first; level--) {
                const s32 index = level - index_offset;
                const Tex* dst;
                if (index == -2) {
                    if (param->mIsReduceMergeBuf.ref())
                        break;
                    if (use_clear_graphics_context)
                        mClearGraphicsContext.apply(draw_context);
                    else
                        mBlurGraphicsContext.apply(draw_context);
                    dst = &context.mTexGlare;
                } else {
                    mBlurGraphicsContext.apply(draw_context);
                    if (index == -1 && param->mIsReduceMergeBuf.ref())
                        dst = &context.mTexGlare;
                    else
                        dst = &context.mAnamorphicTex[level - 1];
                }

                const sead::Color4f& anamorphic_color = param->mAnamorphicColor.ref();
                sead::Color4f tint;
                const f32 level_f = static_cast<f32>(level);
                tint.r = sead::Mathf::pow(anamorphic_color.r * anamorphic_color.a, level_f);
                tint.g = sead::Mathf::pow(anamorphic_color.g * anamorphic_color.a, level_f);
                tint.b = sead::Mathf::pow(anamorphic_color.b * anamorphic_color.a, level_f);
                tint.a = anamorphic_color.a;
                tint *= color;
                tint *= color.a;

                drawBlur_(draw_context, *dst, context.mAnamorphicTex[level], 1.0f, 0, false, tint,
                          false);
            }
        }
    }

    // The reduced levels are temporary and are released again.
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();
    for (const Tex& tex : context.mAnamorphicTex) {
        if (tex.mIsValid)
            allocator->free(tex.mTextureData);
        tex.mTextureData = nullptr;
        tex.mIsValid = false;
        tex.mIsReduce = false;
    }
}

// NON_MATCHING: identical logic; the compiler keeps the seed index in a narrower integer than the
// original, so the loop compare and the glare-count compare are narrower as well.
void GlareFilter::drawDebug(DrawContext* draw_context, s32 view_index) const {
    if (!mIsDebugDraw)
        return;

    const Context& context = mContexts[view_index];

    sead::GraphicsContext graphics_context;
    graphics_context.setBlendEnable(0, false);
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.apply(draw_context);

    const s32 seed_num = mSeeds.size();
    if (seed_num == 0)
        return;

    const GlareSeed* seed = mSeeds.getBufferPtr();
    for (s32 i = 0; i != seed_num; i++, seed++) {
        if (i >= mGlareNum)
            break;

        utl::DevTools::drawPointLight(draw_context, seed->mPosition, seed->mRadius * 0.5f,
                                      seed->mColor, context.mViewMatrix, context.mProjectionMatrix);
    }
}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the glare filter in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::GlareFilter,
                                                agl::pfx::GlareFilterParameter>;
