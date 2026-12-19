#include "KingSystem/Graphics/aglShadowMask.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGraphicsContextFields.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglPrimitiveShape.h"

namespace agl::sdw {

namespace {

// The index of the shadow mask program in the shader holder.
constexpr s32 cShadowMaskProgramIndex = 118;

// sead::Matrix44CalcCommon::multiply is not inlined by this compiler even though the original
// inlines it, so reproduce the concatenation used to build the model matrix here and let it be
// inlined. The maths is the same as sead's Matrix44CalcCommon<f32>::multiply.
KSYS_ALWAYS_INLINE void concatMtx(sead::Matrix44f& o, const sead::Matrix44f& a,
                                  const sead::Matrix44f& b) {
    for (s32 i = 0; i < 4; i++) {
        for (s32 j = 0; j < 4; j++)
            o.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] +
                        a.m[i][3] * b.m[3][j];
    }
}

}  // namespace

ShadowMask::ShadowMask()
    : mObjectNumMax(16), mCalcStrength(1.0f), mStrength(1.0f), mSourceNum(8), mFlags(0),
      mCalcFlags(0) {}

ShadowMask::~ShadowMask() {
    mObjects.freeBuffer();

    for (Context& context : mContexts) {
        context.mSphereUniformBlocks.freeBuffer();
        context.mCylinderUniformBlocks.freeBuffer();
    }
    mContexts.freeBuffer();
}

// NON_MATCHING: the default colours and the loop bounds are materialized with a different
// instruction mix (a single paired store of a preloaded constant instead of two stores of values
// loaded from memory) and the register allocation and schedule differ; the allocations,
// declarations, data written and calls are identical and in the same order.
void ShadowMask::initialize(s32 cascade_num, s32 object_num_max, sead::Heap* heap) {
    mObjectNumMax = object_num_max;
    mObjectNum = 0;

    mQuadAttribute.create(1, heap);
    mQuadAttribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getQuadVtxBuffer(), 0);
    mQuadAttribute.setUp();

    mSphereAttribute.create(1, heap);
    mSphereAttribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getSphereVtxBuffer(), 0);
    mSphereAttribute.setUp();

    mCylinderAttribute.create(1, heap);
    mCylinderAttribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getCylinderVtxBuffer(),
                                       0);
    mCylinderAttribute.setUp();

    mObjects.tryAllocBuffer(mObjectNumMax, heap);
    for (s32 i = 0; i < mObjects.size(); i++) {
        Shape& object = mObjects[i];
        object.mPosition.set(0.0f, 0.0f, 0.0f);
        object.mRadius = 100.0f;
        object.mHeight = 0.0f;
        object.mColor = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        object.mScale = 2.0f;
    }

    mSourceObjects.tryAllocBuffer(8, heap);
    for (s32 i = 0; i < mSourceObjects.size(); i++) {
        Shape& source = mSourceObjects[i];
        source.mPosition.set(0.0f, 0.0f, static_cast<f32>(i * -1000));
        source.mRadius = 1000.0f;
        source.mHeight = 0.0f;
        source.mScale = 2.0f;
    }

    mContexts.tryAllocBuffer(cascade_num, heap);
    for (s32 i = 0; i < mContexts.size(); i++) {
        Context& context = mContexts[i];
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mTempTextureData = nullptr;

        context.mSphereUniformBlocks.tryAllocBuffer(mObjectNumMax, heap);
        for (s32 j = 0; j < mObjectNumMax; j++) {
            if (i == 0 && j == 0) {
                context.mSphereUniformBlocks[j].startDeclare(5, heap);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Vec3, 1, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Bool, 1, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            } else {
                context.mSphereUniformBlocks[j].declare(
                    *mContexts.unsafeGet(0)->mSphereUniformBlocks.unsafeGet(0));
            }
            context.mSphereUniformBlocks[j].create(heap, 1, 1);
        }

        context.mCylinderUniformBlocks.tryAllocBuffer(mObjectNumMax, heap);
        for (s32 j = 0; j < mObjectNumMax; j++) {
            if (i == 0 && j == 0) {
                context.mCylinderUniformBlocks[j].startDeclare(4, heap);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            } else {
                context.mCylinderUniformBlocks[j].declare(
                    *mContexts.unsafeGet(0)->mCylinderUniformBlocks.unsafeGet(0));
            }
            context.mCylinderUniformBlocks[j].create(heap, 1, 1);
        }

        context.mScreenUniformBlock.startDeclare(5, heap);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mScreenUniformBlock.create(heap, 1, 1);
    }

    mDebugTexturePage.setUp(cascade_num, "ShadowMask", heap);
}

void ShadowMask::calc() {
    if (!(mFlags & 1))
        return;

    mCalcStrength = mStrength;
    mObjectNum = 0;

    for (s32 i = 0; i < mSourceNum; i++) {
        const Shape& source = mSourceObjects[i];
        const f32 radius = source.mRadius;
        const f32 height = source.mHeight;
        const f32 scale = source.mScale;
        if (height == 0.0f) {
            if (mObjectNum < mObjectNumMax) {
                const s32 index = mObjectNum++;
                mObjects[index].mType = 0;
                mObjects[index].mPosition = source.mPosition;
                mObjects[index].mRadius = radius;
                mObjects[index].mColor = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
                mObjects[index].mScale = scale;
            }
        } else {
            if (mObjectNum < mObjectNumMax) {
                const s32 index = mObjectNum++;
                mObjects[index].mType = 1;
                mObjects[index].mPosition = source.mPosition;
                mObjects[index].mRadius = radius;
                mObjects[index].mHeight = height;
                mObjects[index].mColor = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
                mObjects[index].mScale = scale;
            }
        }
    }
}

// NON_MATCHING: sead's Matrix44CalcCommon::multiply is not inlined by this compiler (the model
// concatenation is, via concatMtx, but the two view-matrix products are emitted as calls and are
// not vectorized), so the register allocation and schedule differ; the matrices, the position and
// the uniform data written are identical.
void ShadowMask::calcGPUSphere(s32 index, const Context& context, const sead::Matrix34f& mtx34,
                               const sead::Matrix44f& mtx44) const {
    const Shape& object = mObjects[index];
    const f32 radius = object.mRadius;
    const f32 height = object.mType == 1 ? object.mHeight : object.mRadius;

    sead::Matrix44f scale_mtx(radius, 0.0f, 0.0f, 0.0f, 0.0f, height, 0.0f, 0.0f, 0.0f, 0.0f,
                              radius, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    sead::Matrix44f translate_mtx(1.0f, 0.0f, 0.0f, object.mPosition.x, 0.0f, 1.0f, 0.0f,
                                  object.mPosition.y, 0.0f, 0.0f, 1.0f, object.mPosition.z, 0.0f,
                                  0.0f, 0.0f, 1.0f);
    sead::Matrix44f model;
    concatMtx(model, translate_mtx, scale_mtx);
    sead::Matrix44f mtx;
    mtx.setMul(mtx34, model);
    sead::Matrix44f mvp;
    mvp.setMul(mtx44, mtx);

    const UniformBlock& block = context.mSphereUniformBlocks[index];
    block.setData_(block.mGpuAddr, 0, &mvp, 0, 4);

    sead::Vector3f position = mtx34.getTranslation() + mtx34.getBase(0) * object.mPosition.x +
                              mtx34.getBase(1) * object.mPosition.y +
                              mtx34.getBase(2) * object.mPosition.z;
    block.setData_(block.mGpuAddr, 1, &position, 0, 1);

    f32 param;
    if (radius > 0.0f)
        param = 1.0f / (radius * 0.5f);
    else
        param = 1000000.0f;
    block.setData_(block.mGpuAddr, 2, &param, 0, 1);

    block.setData_(block.mGpuAddr, 3, &object.mColor, 0, 1);

    f32 scale = object.mScale;
    block.setData_(block.mGpuAddr, 4, &scale, 0, 1);

    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);
}

// NON_MATCHING: sead's Matrix44CalcCommon::multiply is not inlined by this compiler (the model
// concatenation is, via concatMtx, but the two view-matrix products are emitted as calls and are
// not vectorized), so the register allocation and schedule differ; the matrices, the inverted
// matrix and the uniform data written are identical.
void ShadowMask::calcGPUCylinder(s32 index, const Context& context, const sead::Matrix34f& mtx34,
                                 const sead::Matrix44f& mtx44) const {
    const Shape& object = mObjects[index];

    sead::Matrix44f scale_mtx(object.mRadius, 0.0f, 0.0f, 0.0f, 0.0f, object.mHeight, 0.0f, 0.0f,
                              0.0f, 0.0f, object.mRadius, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    sead::Matrix44f translate_mtx(1.0f, 0.0f, 0.0f, object.mPosition.x, 0.0f, 1.0f, 0.0f,
                                  object.mPosition.y, 0.0f, 0.0f, 1.0f, object.mPosition.z, 0.0f,
                                  0.0f, 0.0f, 1.0f);
    sead::Matrix44f model;
    concatMtx(model, translate_mtx, scale_mtx);
    sead::Matrix44f mtx;
    mtx.setMul(mtx34, model);
    sead::Matrix44f mvp;
    mvp.setMul(mtx44, mtx);

    const UniformBlock& block = context.mCylinderUniformBlocks[index];
    block.setData_(block.mGpuAddr, 0, &mvp, 0, 4);

    sead::Matrix44f invMtx;
    invMtx.setInverse(mtx);
    block.setData_(block.mGpuAddr, 1, &invMtx, 0, 4);

    block.setData_(block.mGpuAddr, 2, &object.mColor, 0, 1);

    f32 scale = object.mScale;
    block.setData_(block.mGpuAddr, 3, &scale, 0, 1);

    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);
}

// Sets up the screen uniform block from the view the mask is computed for and rasterizes every
// object of the mask.
// NON_MATCHING: the same uniform values are written with the same calls in the same order; only
// the code generation differs (the view distances stay in different registers, the non-negative
// width is folded when the pixel scale is built and the stack temporaries are placed differently).
void ShadowMask::calcGPU(s32 context_index, const sead::Matrix34f& mtx34,
                         const sead::Matrix44f& mtx44, f32 near, f32 far, f32 tan_half_fovy,
                         f32 aspect, s32 width, s32 height) const {
    const Context& context = mContexts[context_index];
    if (!(mCalcFlags & 1))
        return;

    const UniformBlock& block = context.mScreenUniformBlock;
    const f32 f = static_cast<f32>(width);
    const f32 g = static_cast<f32>(height);
    const f32 pixel_scale[4] = {0.25f / f, 0.25f / g, -0.5f / f, -0.5f / g};
    block.setData_(block.mGpuAddr, 0, &near, 0, 1);
    const f32 far_minus_near = far - near;
    block.setData_(block.mGpuAddr, 1, &far_minus_near, 0, 1);
    block.setData_(block.mGpuAddr, 2, &mCalcStrength, 0, 1);
    const sead::Vector2f fov(tan_half_fovy * aspect, tan_half_fovy);
    block.setData_(block.mGpuAddr, 3, &fov, 0, 1);
    block.setData_(block.mGpuAddr, 4, pixel_scale, 0, 1);
    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);

    for (s32 i = 0; i < mObjectNum; i++) {
        const Shape& object = mObjects[i];
        if (object.mType == 1)
            calcGPUCylinder(i, context, mtx34, mtx44);
        else if (object.mType == 0)
            calcGPUSphere(i, context, mtx34, mtx44);
    }
}

// NON_MATCHING: the same attribute, shader, samplers, uniform blocks and draw call are issued in
// the same order; only the register allocation, the scheduling of the buffer address loads and the
// stack slot the uniform address is passed in differ.
void ShadowMask::drawPrimSphere(DrawContext* draw_context, s32 object_index, const Context& context,
                                const utl::PrimitiveShape* shape,
                                const ShaderProgram* shader) const {
    ShaderProgram* variation = shader->getVariation(2 + ((mCalcFlags >> 2) & 1));

    mSphereAttribute.activate(draw_context);
    variation->activate(draw_context, true);
    context.mShadowTextureSampler.activate(draw_context, variation->getSamplerLocation(0), -1,
                                           false);

    const UniformBlock& screen_block = context.mScreenUniformBlock;
    const u64 screen_addr =
        nvnBufferGetAddress(screen_block.getBufferObj()) +
        screen_block.mViewStride * screen_block.mViewIndex * screen_block.mStride;
    screen_block.setUniform(draw_context, reinterpret_cast<u64>(&screen_addr),
                            variation->getUniformBlockLocation(0), 0, screen_block.mSize);

    const UniformBlock& block = context.mSphereUniformBlocks[object_index];
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewStride * block.mViewIndex * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                     variation->getUniformBlockLocation(1), 0, block.mSize);

    const IndexStream& index_stream = shape->getSphereIdxStream(
        utl::PrimitiveShape::Quality::Middle, utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                     static_cast<NVNindexType>(index_stream.getFormat()),
                                     index_stream.getNumIndices(),
                                     nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

// NON_MATCHING: the same attribute, shader, samplers, uniform blocks and draw call are issued in
// the same order; only the register allocation, the scheduling of the buffer address loads and the
// stack slot the uniform address is passed in differ.
void ShadowMask::drawPrimCylinder(DrawContext* draw_context, s32 object_index,
                                  const Context& context, const utl::PrimitiveShape* shape,
                                  const ShaderProgram* shader) const {
    ShaderProgram* variation = shader->getVariation(4 + ((mCalcFlags >> 2) & 1));

    mCylinderAttribute.activate(draw_context);
    variation->activate(draw_context, true);
    context.mShadowTextureSampler.activate(draw_context, variation->getSamplerLocation(0), -1,
                                           false);

    const UniformBlock& screen_block = context.mScreenUniformBlock;
    const u64 screen_addr =
        nvnBufferGetAddress(screen_block.getBufferObj()) +
        screen_block.mViewStride * screen_block.mViewIndex * screen_block.mStride;
    screen_block.setUniform(draw_context, reinterpret_cast<u64>(&screen_addr),
                            variation->getUniformBlockLocation(0), 0, screen_block.mSize);

    const UniformBlock& block = context.mCylinderUniformBlocks[object_index];
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewStride * block.mViewIndex * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                     variation->getUniformBlockLocation(2), 0, block.mSize);

    const IndexStream& index_stream = shape->getCylinderIdxStream(
        utl::PrimitiveShape::Quality::Middle, utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                     static_cast<NVNindexType>(index_stream.getFormat()),
                                     index_stream.getNumIndices(),
                                     nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

// Composites the offscreen mask texture over the scene render target with a full screen quad.
// NON_MATCHING: the same graphics state, samplers, uniform block and draw call are issued in the
// same order; only the register allocation and the stack placement of the graphics state object
// and of the uniform address differ.
void ShadowMask::drawFullScrQuad(DrawContext* draw_context, const Context& context) const {
    const utl::PrimitiveShape* shape = utl::PrimitiveShape::instance();
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cShadowMaskProgramIndex);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, true);
    GraphicsContextFields* fields = reinterpret_cast<GraphicsContextFields*>(&graphics_context);
    GraphicsContextFields::BlendTarget& blend_target = fields->mBlendTargets[0];
    blend_target.sourceColorFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_DST_COLOR);
    blend_target.sourceAlphaFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_DST_COLOR);
    blend_target.destinationColorFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ZERO);
    blend_target.destinationAlphaFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ZERO);
    fields->mColorMask = (fields->mColorMask & ~0xF) | 0x7;
    graphics_context.apply(draw_context);

    program = program->getVariation(0);
    mQuadAttribute.activate(draw_context);
    program->activate(draw_context, true);
    context.mMaskTextureSampler.applyTextureData(*context.mTempTextureData);
    context.mShadowTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
    context.mMaskTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1, false);

    const UniformBlock& block = context.mScreenUniformBlock;
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewStride * block.mViewIndex * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                     program->getUniformBlockLocation(0), 0, block.mSize);

    const IndexStream& index_stream = shape->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                     static_cast<NVNindexType>(index_stream.getFormat()),
                                     index_stream.getNumIndices(),
                                     nvnBufferGetAddress(index_stream.getBufferObj()));
    }
}

// NON_MATCHING: the same texture is allocated and the same render targets are set up in the same
// order; the compiler copies the small render target fields individually instead of with wider
// moves and builds the physical area with float selects instead of integer ones, so the register
// allocation and stack temporaries differ.
void ShadowMask::setupOffscrBuffer(DrawContext* draw_context, const RenderBuffer& render_buffer,
                                   const RenderTargetDepth& render_target_depth,
                                   const Context& context) const {
    const s32 width = sead::Mathu::max(render_target_depth.getWidth(), u32(1));
    const s32 height = sead::Mathi::max(render_target_depth.getMinHeight_(),
                                        static_cast<s32>(render_target_depth.getHeight()));

    TextureData* temp_texture = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, "shadow_mask_temp", TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,
        static_cast<u32>(width), height, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    context.mTempTextureData = temp_texture;
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderTargetColor.applyTextureData(*temp_texture);
    context.mShadowTextureSampler.mSamplerObject.mMagFilter = 0;
    context.mShadowTextureSampler.setDirtyFlag(4);
    context.mShadowTextureSampler.mSamplerObject.mMinFilter = 0;
    context.mShadowTextureSampler.setDirtyFlag(4);

    context.mRenderTargetDepth.applyRenderTarget(render_target_depth);
    context.mRenderBuffer.setRenderTargetDepth(&context.mRenderTargetDepth);
    context.mRenderBuffer.setVirtualSize(
        sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));
    context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, static_cast<f32>(width),
                                          static_cast<f32>(height));
    context.mRenderBuffer.bind(draw_context);
    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);
    context.mRenderTargetColor.invalidateGPUCache(draw_context);
    context.mRenderBuffer.clear(draw_context, sead::FrameBuffer::cColor,
                                sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
}

// NON_MATCHING: the same passes and draws are issued in the same order; only the register
// allocation, the layout of the object type dispatch and the scheduling of two graphics state
// stores differ.
void ShadowMask::draw(DrawContext* draw_context, s32 context_index,
                      const RenderBuffer& render_buffer,
                      const RenderTargetDepth& render_target_depth,
                      const TextureData& texture_data) const {
    const Context& context = mContexts[context_index];
    if (!(mCalcFlags & 1))
        return;

    context.mShadowTextureSampler.applyTextureData(texture_data);
    setupOffscrBuffer(draw_context, render_buffer, render_target_depth, context);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(!(mCalcFlags & 2));
    GraphicsContextFields* fields = reinterpret_cast<GraphicsContextFields*>(&graphics_context);
    fields->mDepthFunc = static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_GREATER);
    graphics_context.setBlendEnable(0, true);
    GraphicsContextFields::BlendTarget& blend_target = fields->mBlendTargets[0];
    blend_target.sourceColorFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_COLOR);
    blend_target.sourceAlphaFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_COLOR);
    blend_target.destinationColorFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE);
    blend_target.destinationAlphaFactor =
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE);
    fields->mColorMask = (fields->mColorMask & ~0xF) | 0x7;
    graphics_context.setDepthWriteEnable(false);
    fields->mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_FRONT);
    graphics_context.apply(draw_context);

    const utl::PrimitiveShape* shape = utl::PrimitiveShape::instance();
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cShadowMaskProgramIndex);

    for (s32 i = 0; i < mObjectNum; i++) {
        const Shape& object = mObjects[i];
        if (object.mType == 1)
            drawPrimCylinder(draw_context, i, context, shape, program);
        else if (object.mType == 0)
            drawPrimSphere(draw_context, i, context, shape, program);
    }

    sead::Viewport viewport(render_buffer);
    viewport.apply(draw_context, render_buffer);
    render_buffer.bind(draw_context);
    context.mRenderTargetColor.invalidateGPUCache(draw_context);
    drawFullScrQuad(draw_context, context);
    utl::DynamicTextureAllocator::instance()->free(context.mTempTextureData);
}

}  // namespace agl::sdw
