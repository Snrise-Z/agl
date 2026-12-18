#include "effect/aglFxDecalAoMgr.h"

#include <gfx/seadViewport.h>
#include <math/seadBoundBox.h>
#include <math/seadVector.h>

#include "basis/seadNew.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemBlock.h"
#include "detail/aglRootNode.h"
#include "effect/aglFxDecalTextureDrawer.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::fx {

namespace {

/// The AO decal texture and the temporary it is rendered through are always 256x256.
constexpr s32 cAoTexSize = 0x100;

}  // namespace

// NON_MATCHING: the compiler groups the zero stores of the two GPU addresses around the
// mIsR8Format store in a different order; the same members are initialised to the same values.
DecalAoMgr::DecalAoMgr()
    : mFlags(0), mUpdateCount(0), mMaxObjectNum(-1), mMaxTextureNum(-1), mTextureAryFlags(0),
      mImageMemAddr(), mMipMemAddr(), mIsR8Format(false) {
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");
    mFlags |= Flag_Enable;
}

DecalAoMgr::~DecalAoMgr() {
    mDebugTexturePage.cleanUp();

    if (mImageMemAddr.isValid())
        mImageMemAddr.deleteGPUMemBlock();
    if (mMipMemAddr.isValid())
        mMipMemAddr.deleteGPUMemBlock();
}

void DecalAoMgr::initialize(s32 primNumMax, s32 maxObjectNum, s32 maxTextureNum, sead::Heap* heap) {
    mMaxObjectNum = maxObjectNum;
    mMaxTextureNum = maxTextureNum;
    mAo.initialize(primNumMax, true, heap);
    mObjects.allocBuffer(mMaxObjectNum, heap, 8);
    mVisibleObjects.allocBuffer(mMaxObjectNum, heap, 8);
    mDebugTexturePage.setUp(primNumMax, "DecalAoMgr", heap);
}

// NON_MATCHING: the compiler keeps the texture sizes and the temporary GPU addresses in
// different registers and lays the temporary addresses out in different stack slots, which makes
// the frame larger; the same texture and memory blocks are created and the same addresses written.
void DecalAoMgr::initializeTextureAry(sead::Heap* heap, s32 width, s32 height,
                                      agl::TextureFormat format) {
    if (format == TextureFormat::cTextureFormat_R8_uNorm) {
        mIsR8Format = true;
        mAo.mIsR8Format = 1;
    } else {
        mIsR8Format = false;
    }

    mTextureDataAry.initialize_(TextureType::cTextureType_1D_Array, format, width, height,
                                mMaxTextureNum, 1, static_cast<TextureAttribute>(0),
                                static_cast<MultiSampleType>(0), true);

    const s32 alignment = mTextureDataAry.mSurface.mAlignment;
    const s32 storage_size = mTextureDataAry.mSurface.mStorageSize;
    const s32 mip_size = mTextureDataAry.mSurface.mMipSize;

    GPUMemBlock<u8>* image_block = new (heap, 8) GPUMemBlock<u8>;
    image_block->allocBuffer_(storage_size, heap, alignment, static_cast<MemoryAttribute>(0));
    mImageMemAddr = GPUMemAddrBase(*image_block, 0);

    GPUMemBlock<u8>* mip_block = new (heap, 8) GPUMemBlock<u8>;
    mip_block->allocBuffer_(mip_size, heap, alignment, static_cast<MemoryAttribute>(0));
    mMipMemAddr = GPUMemAddrBase(*mip_block, 0);

    mTextureDataAry.setImagePtr(mImageMemAddr.getVoidAddr(), 0);

    if (mMipMemAddr.isValid())
        mTextureDataAry.setMipPtr(mMipMemAddr.getVoidAddr());

    mImageMemAddr.flushCPUCache(storage_size);

    if (mMipMemAddr.isValid())
        mMipMemAddr.flushCPUCache(mip_size);
}

void DecalAoMgr::calc() {
    mVisibleObjects.clear();
    mAo.calc();
    mAo.clearAllPrim();

    for (s32 i = 0; i < mObjects.size(); ++i) {
        DecalAoObject* object = mObjects[i];

        if (!(object->mFlags & DecalAoObject::Flag_Enable))
            continue;

        object->calc();

        if (object->mFlags & DecalAoObject::Flag_Visible)
            mVisibleObjects.pushBack(object);

        if (object->mFlags & DecalAoObject::Flag_AddPrim) {
            object->mFlags &= ~DecalAoObject::Flag_AddPrim;

            const sead::Vector3f pos(object->mMatrix.m[0][3], object->mMatrix.m[1][3],
                                     object->mMatrix.m[2][3]);
            sead::Vector3f angle;
            object->mMatrix.getRotation(angle);

            mAo.addPrim(pos, angle, object->mSize, object->mColor, object->mTextureIndex,
                        object->mAlpha, true);
        }
    }
}

void DecalAoMgr::updateGPU() {
    mUpdateCount = 0;
}

void DecalAoMgr::calcGPU(s32 index, const sead::Matrix34f& mtx34, const sead::Matrix44f& mtx44,
                         f32 a, f32 b, f32 c, f32 d) const {
    if (!(mFlags & Flag_Enable))
        return;

    mAo.calcGPU(index, mtx34, mtx44, a, b, c, d);
}

// NON_MATCHING: the compiler assigns the object, the temporary texture and the render buffer to
// different registers, so it needs one extra copy, and it schedules the loop-invariant setup of
// the frame differently; the same objects are drawn and the same textures are copied.
void DecalAoMgr::updateDecal_draw(agl::DrawContext* draw_context) {
    if (!(mFlags & Flag_Enable))
        return;

    if (mUpdateCount.fetchAdd(1) != 0)
        return;

    for (s32 i = 0; i < mVisibleObjects.size(); ++i) {
        DecalAoObject* object = mVisibleObjects[i];

        constexpr u32 cVisibleFlags = DecalAoObject::Flag_Enable | DecalAoObject::Flag_Visible;
        if ((object->mFlags & cVisibleFlags) != cVisibleFlags)
            continue;

        object->mFlags &= ~DecalAoObject::Flag_Visible;

        TextureData* tmp = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "decalAoTmp", TextureFormat::cTextureFormat_Depth_32, cAoTexSize,
            cAoTexSize, 1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0),
            true, false);

        mRenderTargetDepth.applyTextureData(*tmp);
        mRenderBuffer.setRenderTargetDepth(&mRenderTargetDepth);
        const sead::Vector2f virtual_size(static_cast<f32>(cAoTexSize),
                                          static_cast<f32>(cAoTexSize));
        mRenderBuffer.setVirtualSize(virtual_size);
        mRenderBuffer.setPhysicalArea(sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), virtual_size));
        mTextureSampler.applyTextureData(*tmp);
        mTextureSampler.mSamplerObject.mWrapModeS = 7;
        mTextureSampler.mSamplerObject.mWrapModeT = 7;
        mTextureSampler.mSamplerObject.mWrapModeR = 7;
        mTextureSampler.setDirtyFlag(2);
        sead::Viewport viewport(mRenderBuffer);
        viewport.apply(draw_context, mRenderBuffer);
        mRenderBuffer.bind(draw_context);
        mRenderBuffer.clear(draw_context, sead::FrameBuffer::cDepth, sead::Color4f::cBlack, 1.0f,
                            0);

        object->preDraw();
        object->draw(draw_context, mRenderBuffer, viewport);

        mRenderTargetDepth.invalidateGPUCache(draw_context);

        DecalTextureDrawer::drawTextureAry(draw_context, object->mUniformBlock, &mTextureDataAry,
                                           object->mTextureIndex, tmp, 0, object->mBlurLevel,
                                           mIsR8Format);

        utl::DynamicTextureAllocator::instance()->free(tmp);
    }

    mAo.getTextureSampler().applyTextureData(mTextureDataAry);
}

void DecalAoMgr::draw(agl::DrawContext*, s32) const {}

void DecalAoMgr::drawDebug(agl::DrawContext* draw_context, s32) const {
    for (s32 i = 0; i < mObjects.size(); ++i) {
        DecalAoObject* object = mObjects[i];

        if (!(object->mFlags & DecalAoObject::Flag_Enable))
            continue;

        if ((mFlags & Flag_Debug) || (object->mFlags & DecalAoObject::Flag_Debug))
            object->drawDebug(draw_context);
    }
}

}  // namespace agl::fx
