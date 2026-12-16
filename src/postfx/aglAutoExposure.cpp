#include "postfx/aglAutoExposure.h"

#include <basis/seadNew.h>
#include <gfx/seadViewport.h>

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglDrawContext.h"

namespace agl::pfx {

AutoExposure::Context::Context() {}

AutoExposure::Context::~Context() {}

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

}  // namespace agl::pfx
