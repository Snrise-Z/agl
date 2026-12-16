#include "effect/aglFxDecalTrailMgr.h"

#include <basis/seadNew.h>

#include "detail/aglRootNode.h"

namespace agl::fx {

DecalTrailMgr::DecalTrailMgr()
    : mUniformBlockNum(0), mUniformBlocks(nullptr), mViewIndex(0), mFlags(0), mMaxTrailNum(0),
      mParam0(-1.0f, 2.0f, 3.0f, -4.0f), mParam1(0.0035f, 0.1f), mParam2(4.0f),
      mParam3(1.0f, 0.0f, -1.0f, 0.0f) {
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mFlags |= Flag_Enable;
}

// NON_MATCHING: the compiler keeps the address of mTrails live across the delete loop instead of
// recomputing it on every call, which costs one extra callee-saved register; the same trails are
// deleted and the same buffers freed.
DecalTrailMgr::~DecalTrailMgr() {
    for (s32 i = 0; i < mTrails.size(); ++i)
        delete mTrails[i];

    mTrails.clear();
    mTrails.freeBuffer();
    mVisibleTrails.freeBuffer();
}

// NON_MATCHING: the compiler turns both element loops into an upward counter instead of the
// original downward one and schedules the independent member stores in a different order; the same
// allocations, declarations and creations are performed.
void DecalTrailMgr::initialize(s32 maxBlockNum, s32 maxTrailNum, sead::Heap* heap) {
    mMaxTrailNum = maxTrailNum;
    mMaxUniformBlockNum = maxBlockNum;
    mTrails.allocBuffer(maxTrailNum, heap, 8);
    mVisibleTrails.allocBuffer(maxTrailNum, heap, 8);

    if (maxBlockNum > 0) {
        UniformBlock* blocks = new (heap, 8, std::nothrow) UniformBlock[maxBlockNum];
        if (blocks) {
            mUniformBlockNum = maxBlockNum;
            mUniformBlocks = blocks;
        }
    }

    UniformBlock* block = mUniformBlocks;
    const s32 num = mUniformBlockNum;
    for (s32 i = 0; i < num; ++i, ++block) {
        if (i == 0) {
            block->startDeclare(9, heap);
            block->declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block->declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block->declare_(UniformBlock::Type_Bool, 1, 0, 1);
            block->declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            block->declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            block->declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            block->declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            block->declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            block->declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        } else {
            block->declare(*mUniformBlocks);
        }

        block->create(heap, 2, 1);
    }
}

// NON_MATCHING: the compiler addresses the uniform blocks through a byte offset instead of a
// running element pointer and re-inserts the array bounds checks in the flag propagation that the
// original elides; the same blocks are updated and the same flags propagated.
void DecalTrailMgr::calc() {
    mViewIndex = 1 - mViewIndex;

    UniformBlock* block = mUniformBlocks;
    const s32 num = mUniformBlockNum;
    for (s32 i = 0; i < num; ++i, ++block) {
        block->mViewIndex = mViewIndex;
        block->mGpuAddr = block->mMemAddr.getAlignmentAddress() +
                          mViewIndex * block->mViewStride * block->mStride;
    }

    mVisibleTrails.clear();
    for (s32 i = 0; i < mTrails.size(); ++i) {
        mTrails[i]->calc();
        mVisibleTrails.pushBack(mTrails[i]);

        if (mFlags & Flag_CopyParam0)
            mTrails[i]->mParam0 = mParam0;

        if (mFlags & Flag_Mirror1)
            mTrails[i]->mFlags |= DecalTrail::Flag_4;
        else
            mTrails[i]->mFlags &= ~DecalTrail::Flag_4;

        if (mFlags & Flag_Mirror2)
            mTrails[i]->mFlags |= DecalTrail::Flag_8;
        else
            mTrails[i]->mFlags &= ~DecalTrail::Flag_8;

        if (mFlags & Flag_Mirror4)
            mTrails[i]->mFlags |= DecalTrail::Flag_0x4000000;
        else
            mTrails[i]->mFlags &= ~DecalTrail::Flag_0x4000000;

        if (mFlags & Flag_Mirror5)
            mTrails[i]->mFlags |= DecalTrail::Flag_0x8000000;
        else
            mTrails[i]->mFlags &= ~DecalTrail::Flag_0x8000000;

        mTrails[i]->mFlags = (mFlags & Flag_CopyParam1) ?
                                 (mTrails[i]->mFlags | DecalTrail::Flag_0x10) :
                                 (mTrails[i]->mFlags & ~DecalTrail::Flag_0x10);
        if (mFlags & Flag_CopyParam1)
            mTrails[i]->mParam1 = sead::Vector4f(0.0f, mParam1.x, mParam1.y, mParam2);

        if (mFlags & Flag_Mirror3)
            mTrails[i]->mFlags |= DecalTrail::Flag_0x2000000;
        else
            mTrails[i]->mFlags &= ~DecalTrail::Flag_0x2000000;
    }
}

// NON_MATCHING: the compiler copies the 3x4 matrix to the stack with scalar moves and lays the
// temporary matrices out in different stack slots; the same matrices are inverted, multiplied and
// written to the uniform block.
void DecalTrailMgr::calcGPU(s32 index, const sead::Matrix34f& mtx34, const sead::Matrix44f& mtx44,
                            f32 a, f32 b, f32 c, f32 d) const {
    UniformBlock& block = getUniformBlock(index);

    sead::Matrix44f mtx(mtx34);
    sead::Matrix44f invMtx;
    sead::Matrix44f invMtx44;
    invMtx.setInverse(mtx);
    invMtx44.setInverse(mtx44);

    sead::Matrix44f mul;
    mul.setMul(mtx44, mtx34);

    const sead::Vector4f row(mtx34.m[2][0], mtx34.m[2][1], mtx34.m[2][2], 0.0f);

    block.setData_(block.mGpuAddr, 0, &a, 0, 1);

    const f32 t1 = 1.0f - a / b;
    block.setData_(block.mGpuAddr, 1, &t1, 0, 1);

    const f32 t2 = b - a;
    block.setData_(block.mGpuAddr, 2, &t2, 0, 1);

    const sead::Vector2f t3(c * d, c);
    block.setData_(block.mGpuAddr, 3, &t3, 0, 1);

    block.setData_(block.mGpuAddr, 4, &invMtx, 0, 4);
    block.setData_(block.mGpuAddr, 5, &invMtx44, 0, 4);
    block.setData_(block.mGpuAddr, 6, &mul, 0, 4);
    block.setData_(block.mGpuAddr, 7, &row, 0, 1);
    block.setData_(block.mGpuAddr, 8, &mParam3, 0, 1);

    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);
}

void DecalTrailMgr::draw(DrawContext* drawContext, s32 index, const RenderTargetDepth& depth,
                         const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const {
    if (!(mFlags & Flag_Enable))
        return;

    for (s32 i = 0; i < mVisibleTrails.size(); ++i)
        mVisibleTrails[i]->draw(drawContext, index, depth, sampler, mode);
}

}  // namespace agl::fx
