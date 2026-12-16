#include "cull/aglOcclusionQueryDrawer.h"

#include <new>
#include <basis/seadNew.h>
#include <gfx/seadGraphicsContext.h>
#include "common/aglDrawContext.h"
#include "detail/aglRootNode.h"

namespace agl::cull {

OcclusionQueryDrawer::OcclusionQueryDrawer()
    : mFlag(Flag_Enable | Flag_Draw | Flag_Visible), mNumViews(0), mViewData(nullptr),
      mPointSize(1.0f), mQueryStride(1), mFrameIndex(0) {
    detail::RootNode::setNodeMeta(this, "Icon=SYSTEM");
}

OcclusionQueryDrawer::~OcclusionQueryDrawer() {
    if (mViewData != nullptr) {
        delete[] mViewData;
        mViewData = nullptr;
        mNumViews = 0;
    }

    mQueries.freeBuffer();
}

// NON_MATCHING: identical initialisation; the original walks the view data with a downwards loop
// over a byte offset and materialises the identity matrix from vector constants, while here the
// loop counts upwards and the identity is written element by element.
void OcclusionQueryDrawer::initialize(s32 numViews, s32 queryNumMax, sead::Heap* heap) {
    if (numViews >= 1) {
        ViewData* viewData = new (heap, 8, std::nothrow) ViewData[numViews];
        if (viewData != nullptr) {
            mNumViews = numViews;
            mViewData = viewData;
        }
    }

    for (u32 i = 0; i < mNumViews; i++) {
        ViewData& viewData = mViewData[i];

        if (i == 0) {
            viewData.mBlock.startDeclare(1, heap);
            viewData.mBlock.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
        } else {
            viewData.mBlock.declare(mViewData[0].mBlock);
        }
        viewData.mBlock.create(heap, 2, 1);

        sead::Matrix44CalcCommon<f32>::makeIdentity(viewData.mMatrix);
        viewData.mPosition = sead::Vector3f::zero;
    }

    mQueries.allocBuffer(queryNumMax, heap, 8);

    mBlock.startDeclare(2, heap);
    mBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
    mBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
    mBlock.create(heap, 2, queryNumMax);
}

void OcclusionQueryDrawer::clear() {
    mQueries.clear();
}

// NON_MATCHING: identical logic; the original counts the query loop down over a byte offset and
// folds the block's alignment offset into the element address before mapping the memory pool, while
// here the loop counts upwards and the alignment offset is added after the mapping. Register
// allocation differs.
void OcclusionQueryDrawer::calc() {
    if (!(mFlag & Flag_Enable))
        return;

    mFrameIndex = 1 - mFrameIndex;
    mBlock.mViewIndex = mFrameIndex;
    mBlock.mGpuAddr =
        mBlock.mMemAddr.getAlignmentAddress() + mBlock.mViewStride * mFrameIndex * mBlock.mStride;

    const u32 queryNum = mQueries.size();
    for (u32 i = 0; i < queryNum; i++) {
        OcclusionQuery* query = mQueries[i];
        query->calcGPU(&mBlock, i);
        query->mCounterIndex = (query->mCounterIndex + 1) % 3;

        GPUMemAddrBase addr(mBlock.mMemAddr,
                            (mBlock.mViewStride * mBlock.mViewIndex + i) * mBlock.mStride);
        addr.flushCPUCache(mBlock.mSize);
    }
}

// NON_MATCHING: identical logic; the view data is selected by an index that is scaled afterwards
// instead of a selected element address, and the matrix multiply, the store of the matrix and the
// uniform block stores are scheduled differently. Register allocation differs.
void OcclusionQueryDrawer::calcView(s32 viewIndex, const sead::Matrix34f& view,
                                    const sead::Matrix44f& proj) {
    if (!(mFlag & Flag_Enable))
        return;

    ViewData& viewData = viewIndex < mNumViews ? mViewData[viewIndex] : mViewData[0];

    viewData.mMatrix.setMul(proj, view);

    sead::Matrix34f invView;
    invView.setInverse(view);
    viewData.mPosition = invView.getTranslation();

    viewData.mBlock.mViewIndex = mFrameIndex;
    viewData.mBlock.mGpuAddr = viewData.mBlock.mMemAddr.getAlignmentAddress() +
                               viewData.mBlock.mViewStride * mFrameIndex * viewData.mBlock.mStride;
    viewData.mBlock.setData_(viewData.mBlock.mGpuAddr, 0, &viewData.mMatrix, 0, 4);

    GPUMemAddrBase addr(viewData.mBlock.mMemAddr, viewData.mBlock.mViewStride *
                                                      viewData.mBlock.mViewIndex *
                                                      viewData.mBlock.mStride);
    addr.flushCPUCache(viewData.mBlock.mSize);
}

// The occlusion queries are rendered without depth writes and with every colour channel masked
// out: only the GPU counters matter.
void OcclusionQueryDrawer::draw(DrawContext* drawContext, s32 viewIndex) const {
    if (!(mFlag & Flag_Enable))
        return;
    if (!(mFlag & Flag_Draw))
        return;

    sead::GraphicsContext context;
    context.setColorMask(0);
    context.setDepthTestEnable(true);
    context.setDepthWriteEnable(false);
    context.setBlendEnableMask(0);
    context.setDepthClampEnable(true);
    context.apply(drawContext);

    draw_(drawContext, viewIndex, true);
}

// The debug draw also lets the first few colour channels through so the marked pixels show up.
void OcclusionQueryDrawer::drawDebug(DrawContext* drawContext, s32 viewIndex) const {
    if (!(mFlag & Flag_Enable))
        return;
    if (!(mFlag & Flag_DrawDebug))
        return;

    sead::GraphicsContext context;
    context.setColorMask(context.getColorMask() | 0xF);
    context.setDepthTestEnable(true);
    context.setDepthWriteEnable(false);
    context.setBlendEnableMask(0);
    context.setDepthClampEnable(true);
    context.apply(drawContext);

    draw_(drawContext, viewIndex, false);
}

}  // namespace agl::cull
