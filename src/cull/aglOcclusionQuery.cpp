#include "KingSystem/Graphics/aglOcclusionQuery.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>
#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglOcclusionQueryCylinder.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "detail/aglUniformBlock.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::cull {

namespace {

// The index of the occlusion query program in the shader holder. Every query type renders its
// volume with the variation the query type selects.
constexpr s32 cOcclusionQueryProgramIndex = 112;

}  // namespace

OcclusionQuery::OcclusionQuery() : mCounterIndex(0), mValidMask(0) {}

OcclusionQuery::~OcclusionQuery() {
    nvnBufferFinalize(&mBuffer);
}

void OcclusionQuery::calcGPU(UniformBlock*, s32) const {}

bool OcclusionQuery::isInside_(const sead::Vector3f&) const {
    return false;
}

void OcclusionQuery::loadTypeData(DrawContext*, const UniformBlock&) const {}

void OcclusionQuery::drawIndexStream(DrawContext*, s32, const UniformBlock&, s32) const {}

// NON_MATCHING: identical logic; the temporary address and the buffer builder are assigned separate
// stack slots instead of the builder reusing the address's slot after it is no longer needed.
void OcclusionQuery::initialize(sead::Heap* heap) {
    mQueryBlock.allocBuffer_(0x60, heap, 0x10, MemoryAttribute::CpuGpuUncached);

    GPUMemAddrBase addr(mQueryBlock, 0);
    memset(mQueryBlock.mMemoryBuffer, 0, mQueryBlock.mMemoryBufferSize);
    addr.flushCPUCache(mQueryBlock.mMemoryBufferSize);

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(mQueryBlock.mpMemoryPool),
                               static_cast<ptrdiff_t>(mQueryBlock.getByteOffset()),
                               static_cast<ptrdiff_t>(mQueryBlock.getMemoryBufferSize()));
    nvnBufferInitialize(&mBuffer, &builder);
}

// NON_MATCHING: identical logic; the query offset is sign-extended with an extra instruction and
// the temporary address used for the second cache invalidate is rebuilt instead of reused.
bool OcclusionQuery::getZPassCount(u64* out, s32 index) const {
    GPUMemAddrBase addr(mQueryBlock, index << 5);
    addr.invalidateCPUCache(0x10);
    *out = *reinterpret_cast<const u64*>(mQueryBlock.getAlignmentAddress() + (index << 5));
    addr.invalidateCPUCache(0x10);
    return *out != 0;
}

OcclusionQueryCylinder::OcclusionQueryCylinder()
    : mStart(sead::Vector3f::zero), mRadius(1.0f), mHeight(1.0f) {}

OcclusionQueryCylinder::~OcclusionQueryCylinder() {}

s32 OcclusionQueryCylinder::getType() const {
    // The query type selects the shader variation the query renders with.
    return 2;
}

void OcclusionQueryCylinder::calcGPU(UniformBlock* block, s32 index) const {
    // The shader gets the point the cylinder starts at with its height and then the diameter of
    // the cylinder.
    sead::Vector4f param(mStart.x, mStart.y, mStart.z, mHeight);
    block->setData_(block->mGpuAddr + block->mStride * index, 0, &param, 0, 1);

    param.set(2.0f * mRadius, 0.0f, 0.0f, 0.0f);
    block->setData_(block->mGpuAddr + block->mStride * index, 1, &param, 0, 1);
}

bool OcclusionQueryCylinder::isInside_(const sead::Vector3f&) const {
    return false;
}

void OcclusionQueryCylinder::loadTypeData(DrawContext* draw_context,
                                          const UniformBlock& block) const {
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cOcclusionQueryProgramIndex);
    program = program->getVariation(getType());
    program->activate(draw_context, true);

    const UniformBlockLocation& location = program->getUniformBlockLocation(0);
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewIndex * block.mViewStride * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr), location, 0, block.mSize);

    utl::VertexAttributeHolder::instance()->getCylinderAttribute().activate(draw_context);
}

void OcclusionQueryCylinder::drawIndexStream(DrawContext* draw_context, s32 quality,
                                             const UniformBlock& block, s32 index) const {
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cOcclusionQueryProgramIndex);
    program = program->getVariation(getType());

    const UniformBlockLocation& location = program->getUniformBlockLocation(3);
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     (block.mViewIndex * block.mViewStride + index) * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr), location, 0, block.mSize);

    const IndexStream& index_stream = utl::PrimitiveShape::instance()->getCylinderIdxStream(
        static_cast<utl::PrimitiveShape::Quality>(quality), utl::PrimitiveShape::DrawType::Solid);
    const u32 num_indices = index_stream.getNumIndices();
    if (num_indices == 0)
        return;

    const NVNdrawPrimitive primitive = index_stream.getDrawPrimitive();
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    const NVNbufferAddress address = nvnBufferGetAddress(index_stream.getBufferObj());
    nvnCommandBufferDrawElements(command_buffer, primitive,
                                 static_cast<NVNindexType>(index_stream.getFormat()), num_indices,
                                 address);
}

}  // namespace agl::cull
