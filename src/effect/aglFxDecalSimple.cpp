#include "effect/aglFxDecalSimple.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <gfx/seadGraphicsContext.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "detail/aglUniformBlock.h"
#include "effect/aglFxDecalDrawer.h"
#include "utility/aglPrimitiveShape.h"

namespace agl::fx {

namespace {

/// The shader the decal primitives are drawn with. Its variations select a single channel (red)
/// or a four channel decal texture.
constexpr s32 cDecalSimpleProgramIndex = 145;

/// The number of decal primitives one primitive buffer holds.
constexpr s32 cPrimNumMax = 100;

/// The number of vertex streams a decal primitive consists of: the four columns of its transform,
/// its color and its texture parameters.
constexpr s32 cVtxStreamNum = 6;

}  // namespace

// NON_MATCHING: the compiler merges the zero store of the last default value with the store of the
// neighbouring member into a single wider store and schedules the default value stores before the
// base constructors of the members instead of at the end of the constructor; the same members are
// initialised to the same values.
DecalSimple::DecalSimple()
    : mUniformBlockNum(0), mUniformBlocks(nullptr), mFlags(0), mDefaultPos(0.0f, 0.0f, 0.0f),
      mDefaultAngle(0.0f, 0.0f, 0.0f), mDefaultSize(100.0f, 100.0f, 100.0f), mDefaultAlpha(0.0f),
      mIsR8Format(0), mPrimNum(0), mPrimIndex(0), mIsEnableColorR(true), mIsEnableColorG(true),
      mIsEnableColorB(true), mIsEnableColorA(true), mIsAo(0) {
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mFlags |= Flag_Enable;
}

DecalSimple::~DecalSimple() {
    if (mUniformBlocks != nullptr) {
        delete[] mUniformBlocks;
        mUniformBlocks = nullptr;
        mUniformBlockNum = 0;
    }

    mDebugTexturePage.cleanUp();
}

// NON_MATCHING: the original keeps the uniform block base pointer and its loop bound in callee
// saved registers and builds the GPU addresses of the primitive buffers through named temporaries;
// the same declarations, allocations and buffer setups are issued in the same order here.
void DecalSimple::initialize(s32 prim_num_max, bool is_ao, sead::Heap* heap) {
    if (prim_num_max > 0) {
        Context* contexts = new (heap, 8, std::nothrow) Context[prim_num_max];
        if (contexts != nullptr) {
            mUniformBlockNum = prim_num_max;
            mUniformBlocks = contexts;
        }
    }

    Context* context = mUniformBlocks;
    const s32 num = mUniformBlockNum;
    for (s32 i = 0; i < num; ++i, ++context) {
        UniformBlock& block = context->mUniformBlock;

        if (i == 0) {
            block.startDeclare(8, heap);
            block.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            block.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            block.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            block.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
        } else {
            block.declare(mUniformBlocks->mUniformBlock);
        }

        block.create(heap, 2, 1);
    }

    // An AO decal is only ever drawn into the single decal buffer of the AO pass.
    mBufferNum = is_ao ? 2 : 1;
    mViewIndex = 0;
    mPrevViewIndex = 0;

    for (s32 i = 0; i < mBufferNum; ++i) {
        GPUMemBlock<PrimMat>& mem_block = mPrimMemBlocks[i];
        mem_block.allocBuffer_(sizeof(PrimMat) * cPrimNumMax, heap, 8, MemoryAttribute::Default);

        VertexBuffer& vertex_buffer = mPrimVertexBuffers[i];
        vertex_buffer.setUpBuffer(GPUMemAddr<PrimMat>(mem_block, 0).getVoidAddr(), sizeof(PrimMat),
                                  sizeof(PrimMat) * cPrimNumMax);
        for (s32 stream = 0; stream < cVtxStreamNum; ++stream) {
            vertex_buffer.setUpStream(stream,
                                      VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_A32_float,
                                      stream * sizeof(sead::Vector4f), true);
        }

        VertexAttribute& attribute = mPrimVertexAttributes[i];
        attribute.create(2, heap);
        attribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getCubeVtxBuffer(), 0);
        for (s32 stream = 0; stream < cVtxStreamNum; ++stream)
            attribute.setVertexStream(stream + 1, &vertex_buffer, stream);
        attribute.setUp();
    }

    mDebugTexturePage.setUp(prim_num_max, sead::SafeString("DecalSimple"), heap);
}

void DecalSimple::clearAllPrim() {
    mPrimNum = 0;
    mPrimIndex = 0;
}

// NON_MATCHING: the original copies the 3x4 matrix into the 4x4 matrix with wide vector loads and
// stores while this translation unit copies it element by element; the same matrices are inverted
// and uploaded to the same uniform slots.
void DecalSimple::calcGPU(s32 index, const sead::Matrix34f& mtx34, const sead::Matrix44f& mtx44,
                          f32 a, f32 b, f32 c, f32 d) const {
    const UniformBlock& block = getContext(index).mUniformBlock;

    sead::Matrix44f mtx(mtx34);
    sead::Matrix44f inv_mtx;
    sead::Matrix44f inv_mtx44;
    inv_mtx.setInverse(mtx);
    inv_mtx44.setInverse(mtx44);

    sead::Matrix44f mul;
    mul.setMul(mtx44, mtx);

    block.setData_(block.mGpuAddr, 0, &a, 0, 1);

    const f32 f = 1.0f - a / b;
    block.setData_(block.mGpuAddr, 1, &f, 0, 1);

    const f32 g = b - a;
    block.setData_(block.mGpuAddr, 2, &g, 0, 1);

    const sead::Vector2f uv(c * d, c);
    block.setData_(block.mGpuAddr, 4, &uv, 0, 1);

    block.setData_(block.mGpuAddr, 5, &inv_mtx, 0, 4);
    block.setData_(block.mGpuAddr, 6, &inv_mtx44, 0, 4);
    block.setData_(block.mGpuAddr, 7, &mul, 0, 4);

    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);
}

void DecalSimple::draw(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth,
                       const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const {
    drawPrim(draw_context, index, getContext(index), sampler, mode);
}

// NON_MATCHING: the original passes the address of the uniform block cache to the draw call from a
// frame slot below the graphics context and schedules some of the loads around the draw call
// differently; the same graphics state is set up and the same draw call is issued.
void DecalSimple::drawPrim(DrawContext* draw_context, s32 index, const Context& context,
                           const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const {
    if (mPrimNum == 0)
        return;

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cDecalSimpleProgramIndex);
    program = program->getVariation(mIsR8Format);

    sead::GraphicsContext graphics_context;
    switch (mode) {
    case DecalDrawer::cResolutionMode_Full:
    case DecalDrawer::cResolutionMode_Half:
        graphics_context.setDepthTestEnable(true);
        graphics_context.setDepthWriteEnable(false);
        break;
    case DecalDrawer::cResolutionMode_Quarter:
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        break;
    }
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_GREATER));
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_FRONT));

    if (mFlags & Flag_DepthTestWrite) {
        graphics_context.setDepthTestEnable(true);
        graphics_context.setDepthWriteEnable(true);
    }
    if (mFlags & Flag_NoDepthTestWrite) {
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
    }
    if (mFlags & Flag_DepthTestLEqual) {
        graphics_context.setDepthFunc(
            static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_LEQUAL));
        graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));
    }

    graphics_context.setBlendEnable(0, true);
    if (mIsAo == 1) {
        graphics_context.setBlendFactor(
            0, static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ZERO),
            static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE_MINUS_SRC_ALPHA));
    }

    const u8 color_mask = static_cast<u8>(mIsEnableColorR | (mIsEnableColorG << 1) |
                                          (mIsEnableColorB << 2) | (mIsEnableColorA << 3));
    graphics_context.setColorMask((graphics_context.getColorMask() & ~0xfu) | color_mask);
    graphics_context.apply(draw_context);

    program->activate(draw_context, true);
    sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);
    mTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1, false);

    const UniformBlock& block = context.mUniformBlock;
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewStride * block.mViewIndex * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                     program->getUniformBlockLocation(0), 0, block.mSize);

    mPrimVertexAttributes[mViewIndex].activate(draw_context);

    const IndexStream& index_stream =
        utl::PrimitiveShape::instance()->getCubeIdxStream(utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() != 0) {
        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        const NVNbufferAddress index_buffer = nvnBufferGetAddress(index_stream.getBufferObj());

        if (mPrimNum > 1) {
            nvnCommandBufferDrawElementsInstanced(
                command_buffer, index_stream.getDrawPrimitive(),
                static_cast<NVNindexType>(index_stream.getFormat()), index_stream.getNumIndices(),
                index_buffer, 0, 0, mPrimNum);
        } else {
            nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                         static_cast<NVNindexType>(index_stream.getFormat()),
                                         index_stream.getNumIndices(), index_buffer);
        }
    }
}

}  // namespace agl::fx
