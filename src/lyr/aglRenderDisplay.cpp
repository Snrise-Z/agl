#include "lyr/aglRenderDisplay.h"

#include <basis/seadNew.h>
#include <container/seadBuffer.h>
#include <container/seadPtrArray.h>
#include <gfx/seadViewport.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include <random/seadGlobalRandom.h>

#include "common/aglDisplayList.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglRootNode.h"
#include "lyr/aglLayer.h"
#include "lyr/aglLayerJob.h"
#include "lyr/aglRenderDL.h"
#include "lyr/aglRenderDLBuffer.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::lyr {

// NON_MATCHING: the compiler emits the zero initialisations of the pointer arrays as separate
// stores instead of the overlapping wide stores the original uses; the same fields are zeroed.
RenderDisplay::RenderDisplay()
    : mIndex(0), mDrawMode(0), mRenderBuffer(nullptr), mColorTexture(nullptr),
      mDepthTexture(nullptr), mResolvedTexture(nullptr), mFrameBufferSize(0.0f, 0.0f),
      mRenderDLBuffer(nullptr), mFrameBuffer(nullptr), mFlags(0xa88), mClearFlag(3),
      mClearColor(0.3f, 0.3f, 1.0f, 0.0f), mClearDepth(1.0f), mClearStencil(0),
      mFrameBufferResized(false), mDisplayListSize(0), mDisplayListSizeMax(0) {
    detail::RootNode::setNodeMeta(this, "Icon = SCREEN");
    mFlags &= ~0x800;
    mDrawMode = 1;
}

// NON_MATCHING: the display list's GPU memory address is copied to the stack in reverse member
// order; the same valid blocks are released and the same external control memory is freed.
RenderDisplay::~RenderDisplay() {
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    if (mFlags & 0x4) {
        if (mColorTexture != nullptr) {
            allocator->free(mColorTexture);
            mColorTexture = nullptr;
        }
        if (mDepthTexture != nullptr) {
            allocator->free(mDepthTexture);
            mDepthTexture = nullptr;
        }
        if (mResolvedTexture != nullptr) {
            allocator->free(mResolvedTexture);
            mResolvedTexture = nullptr;
        }
        mFlags &= ~0x4;
    }

    mColorTexture = nullptr;
    mDepthTexture = nullptr;

    mLayerArray.freeBuffer();
    mLayerJobs.freeBuffer();
    mRenderDLArray.freeBuffer();
    mRenderDLPool.freeBuffer();
    mCalledRenderDLArray.freeBuffer();

    if (mRenderBuffer != nullptr) {
        delete mRenderBuffer;
        mRenderBuffer = nullptr;
    }

    for (DisplayList& displayList : mDisplayLists) {
        if (displayList.getBuffer().isValid())
            displayList.getBuffer().deleteGPUMemBlock();
        if (displayList.mFlag.isOn(DisplayList::Flag::cFlagControlMemoryExternal) &&
            displayList.mControlMemory != nullptr)
            operator delete(displayList.mControlMemory);
    }
}

// NON_MATCHING: the temporary GPU addresses are laid out differently on the stack, which makes
// this frame 0x20 bytes larger, and a few loads and stores are scheduled differently; the same
// buffers are allocated and the same fields are set.
void RenderDisplay::initialize(s32 index, const sead::SafeString& name, const sead::Vector2i& size,
                               const sead::Vector2i& position,
                               sead::LogicalFrameBuffer* frameBuffer, s32 numLayers,
                               s32 numDisplayListsPerLayer, bool createFrameBuffer,
                               sead::Heap* heap) {
    mIndex = static_cast<u8>(index);
    mFrameBuffer = frameBuffer;
    mLayerArray.allocBuffer(numLayers, heap, 8);

    mLayerJobs.tryAllocBuffer(2, heap, 8);

    mRenderDLArray.allocBuffer(numDisplayListsPerLayer * numLayers + 8, heap, 8);
    mRenderDLPool.tryAllocBuffer(mRenderDLArray.capacity(), heap, 8);
    mCalledRenderDLArray.allocBuffer(mRenderDLArray.capacity(), heap, 8);

    // The original formats the display name here but does not use the result.
    const sead::FormatFixedSafeString<256> screenName("%s画面", name.cstr());

    mFrameBuffer->setPhysicalArea(0.0f, 0.0f, 0.0f, 0.0f);
    mFrameBuffer->setVirtualSize(
        sead::Vector2f(static_cast<f32>(position.x), static_cast<f32>(position.y)));
    resetFrameBufferSize_(sead::Vector2f(static_cast<f32>(size.x), static_cast<f32>(size.y)));

    mScanOutBuffer.setRenderTargetColor(0, &mScanOutTarget);

    mLayerJobs[0].initialize(LayerJob::Begin, nullptr, heap);
    mLayerJobs[1].initialize(LayerJob::End, nullptr, heap);

    GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
    block->allocBuffer_(0x10, heap, 4, MemoryAttribute::CommandMemory);
    GPUMemAddr<u8> addr(*block, 0);
    mDisplayLists[0].setBuffer(addr, 0x10);
    mDisplayLists[0].setControlMemory(new (heap, 8) u8[0x100], 0x100);

    block = new (heap, 8) GPUMemBlock<u8>;
    block->allocBuffer_(0x10, heap, 4, MemoryAttribute::CommandMemory);
    GPUMemAddr<u8> addr2(*block, 0);
    mDisplayLists[1].setBuffer(addr2, 0x10);
    mDisplayLists[1].setControlMemory(new (heap, 8) u8[0x100], 0x100);

    if (createFrameBuffer)
        mRenderBuffer = new (heap, 8) RenderBuffer();
}

// NON_MATCHING: the compiler turns the physical area's min/max bounds into fmin/fmax instead of the
// compare-and-select sequence the original uses and schedules the copy of the viewport fields
// differently; the same frame buffer size and viewport are set.
void RenderDisplay::resetFrameBufferSize_(const sead::Vector2f& size) {
    if (size.x != mFrameBuffer->getPhysicalArea().getSizeX() ||
        size.y != mFrameBuffer->getPhysicalArea().getSizeY()) {
        mFlags |= 0x100;
        mFrameBuffer->setPhysicalArea(0.0f, 0.0f, size.x, size.y);
        mFrameBufferSize = size;
    }

    mFrameBufferViewport.setByFrameBuffer(*mFrameBuffer);
    mViewport = mFrameBufferViewport;

    if (mRenderBuffer != nullptr) {
        mRenderBuffer->setVirtualSize(mFrameBuffer->getVirtualSize());
        mRenderBuffer->setPhysicalArea(mFrameBuffer->getPhysicalArea());
        mFrameBufferResized = true;
    }
}

// NON_MATCHING: register allocation only. The same textures are freed and the same fields are
// cleared; the original keeps both texture pointer addresses live in callee-saved registers and
// stores them separately, while this build materialises only the colour address and merges the two
// tail stores into one wide store.
void RenderDisplay::freeFrameBuffer() {
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();
    // Keep the two texture addresses live across the branch, as the original does.
    TextureData*& colorTexture = mColorTexture;
    TextureData*& depthTexture = mDepthTexture;

    if (mFlags & 0x4) {
        if (colorTexture != nullptr) {
            allocator->free(colorTexture);
            colorTexture = nullptr;
        }
        if (depthTexture != nullptr) {
            allocator->free(depthTexture);
            depthTexture = nullptr;
        }
        if (mResolvedTexture != nullptr) {
            allocator->free(mResolvedTexture);
            mResolvedTexture = nullptr;
        }
        mFlags &= ~0x4;
    }

    colorTexture = nullptr;
    depthTexture = nullptr;
}

void RenderDisplay::calc() {
    if (mFlags & 0x200) {
        resetFrameBufferSize_(mFrameBufferSize);
        mFlags &= ~0x200;
    }
}

void RenderDisplay::clear() {
    mLayerArray.clear();
    mRenderDLArray.clear();
}

void RenderDisplay::copyScanOutBuffer_() const {
    if (mRenderBuffer == nullptr || mColorTexture == nullptr)
        return;

    mScanOutBuffer.setPhysicalArea(mRenderBuffer->getPhysicalArea());
    mScanOutBuffer.setVirtualSize(mRenderBuffer->getVirtualSize());
    mScanOutTarget.applyTextureData(*mColorTexture);
    mFlags |= 0x400;
}

// NON_MATCHING: the flag test loads the whole word instead of its low byte; the tested bit and the
// randomised layer order are the same.
void RenderDisplay::pushBack(Layer* layer) {
    mLayerArray.pushBack(layer);

    // The layer order is randomised by sorting with a comparator that only looks at a fresh random
    // value, so the heap sort produces a random permutation of the layers.
    if (mFlags & 0x2)
        mLayerArray.heapSort([](const Layer*, const Layer*) {
            return static_cast<s32>(sead::GlobalRandom::instance()->getU32() & 2) - 1;
        });
}

// NON_MATCHING: only the shape of the layer search loop differs (index counter against a
// descending pointer count); the same element is found and the same display lists are invalidated.
void RenderDisplay::erase(Layer* layer) {
    const s32 index = mLayerArray.search(layer);
    if (index == -1)
        return;

    for (RenderDL& renderDL : mRenderDLArray) {
        if (renderDL.mLayer == layer)
            renderDL.DisplayList::mFlag.reset(
                static_cast<u8>(DisplayList::Flag::cFlagValid | DisplayList::Flag::cFlagRecorded));
    }

    mLayerArray.erase(index, 1);
}

// NON_MATCHING: the multisample type and sample count are selected with a computed value instead of
// the original's two arms and several loads and stores are scheduled differently; the same textures
// are allocated, shared and applied to the same render targets.
void RenderDisplay::allocFrameBuffer(MultiSampleType multiSampleType, RenderDisplay* other,
                                     TextureFormat colorFormat, int colorTarget,
                                     TextureFormat depthFormat, int depthTarget, bool flag1,
                                     bool flag2) {
    const u32 width = static_cast<u32>(mFrameBufferSize.x);
    const u32 height = static_cast<u32>(mFrameBufferSize.y);
    const TextureAttribute attribute = TextureAttribute();

    if (multiSampleType == MultiSampleType(0)) {
        mColorTextureData.initialize_(TextureType::cTextureType_2D, colorFormat, width, height, 1,
                                      1, attribute, MultiSampleType(0), true);
        mDepthTextureData.initialize_(TextureType::cTextureType_2D, depthFormat, width, height, 1,
                                      1, attribute, MultiSampleType(0), true);
    } else {
        TextureType type = TextureType::cTextureType_2D;
        MultiSampleType sampleCount = MultiSampleType(0);
        if (multiSampleType >= MultiSampleType(1)) {
            type = TextureType::cTextureType_2D_Array;
            sampleCount = multiSampleType;
        }

        mColorTextureData.initialize_(type, colorFormat, width, height, 1, 1, attribute,
                                      sampleCount, true);
        mDepthTextureData.initialize_(type, depthFormat, width, height, 1, 1, attribute,
                                      sampleCount, true);
        mResolvedTextureData.initialize_(TextureType::cTextureType_2D, colorFormat, width, height,
                                         1, static_cast<u32>(multiSampleType), attribute,
                                         MultiSampleType(0), true);
    }

    if (other == nullptr) {
        if (colorTarget != -1) {
            GPUMemVoidAddr colorAddress{};
            mColorTexture =
                utl::DynamicTextureAllocator::instance()->allocMultiSampleWithoutContext(
                    nullptr, "agl::RenderDisplay(color)", colorFormat, width, height,
                    mColorTextureData.getMultiSampleType(), &colorAddress,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(0), false, flag2);
            mColorTarget.mHiZAddr = colorAddress;
        }

        if (depthTarget != -1) {
            GPUMemVoidAddr depthAddress{};
            mDepthTexture =
                utl::DynamicTextureAllocator::instance()->allocMultiSampleWithoutContext(
                    nullptr, "agl::RenderDisplay(depth)", depthFormat, width, height,
                    mDepthTextureData.getMultiSampleType(), flag1 ? &depthAddress : nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(0), false, flag2);
            mDepthTarget.setHiZBuffer(depthAddress);
        }

        mFlags |= 0x4;
    } else {
        if (colorTarget != -1) {
            mColorTexture = &mColorTextureData;
            mColorTextureData.setImagePtr(other->mColorTexture->getImageAddr(), 0);
            mColorTarget.mHiZAddr = other->mColorTarget.mHiZAddr;

            if (other->mResolvedTexture == nullptr) {
                mResolvedTexture = nullptr;
            } else {
                mResolvedTexture = &mResolvedTextureData;
                mResolvedTextureData.setImagePtr(other->mResolvedTexture->getImageAddr(), 0);
            }
        }

        if (depthTarget != -1) {
            mDepthTexture = &mDepthTextureData;
            mDepthTextureData.setImagePtr(other->mDepthTexture->getImageAddr(), 0);
            mDepthTarget.setHiZBuffer(other->mDepthTarget.mHiZAddr);
        }

        mFlags &= ~0x4;
    }

    if (mColorTexture == nullptr) {
        mRenderBuffer->setRenderTargetColor(0, nullptr);
    } else {
        mRenderBuffer->setRenderTargetColor(0, &mColorTarget);
        mColorTarget.applyTextureData(*mColorTexture);
    }

    if (mDepthTexture == nullptr) {
        mRenderBuffer->setRenderTargetDepth(nullptr);
    } else {
        mRenderBuffer->setRenderTargetDepth(&mDepthTarget);
        mDepthTarget.applyTextureData(*mDepthTexture);
    }

    if (mResolvedTexture != nullptr)
        mResolvedTarget.applyTextureData(*mResolvedTexture);
}

}  // namespace agl::lyr
