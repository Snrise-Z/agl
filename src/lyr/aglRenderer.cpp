#include "lyr/aglRenderer.h"

#include <basis/seadNew.h>
#include <container/seadPtrArray.h>
#include <controller/seadController.h>
#include <mc/seadCoreInfo.h>
#include <mc/seadJobQueue.h>
#include <prim/seadSafeString.h>

#include "common/aglDrawContext.h"
#include "detail/aglRootNode.h"
#include "lyr/aglLayer.h"
#include "lyr/aglLayerJob.h"
#include "lyr/aglRenderDL.h"
#include "lyr/aglRenderDisplay.h"

namespace agl::lyr {

namespace {

/// The names of the two render displays that a renderer creates; these are the strings that
/// .data:0x71024c2418 points to (0x7101df9be8 "TV" and 0x7101df9beb "DRC").
const char* const cDisplayNames[2] = {"TV", "DRC"};

}  // namespace

SEAD_SINGLETON_DISPOSER_IMPL(Renderer)

// NON_MATCHING: the compiler merges the zero stores and schedules the constant materialization
// differently; the same fields are initialized.
Renderer::CreateArg::CreateArg()
    : mNumDisplays(2), mNumLayers(0x20), mNumDisplayListsPerLayer(0x20), mDLBufferSize(0x400000),
      mDLBufferSize2(0x100000), mDLBufferCount(2), mFlags(0), mMultiSampleType(0),
      mFrameBuffers{nullptr, nullptr} {
    mDisplaySize[0] = sead::Vector2i(1280, 720);
    mDisplaySize[1] = sead::Vector2i(1280, 720);
    mDisplayPosition[0] = sead::Vector2i(1280, 720);
    mDisplayPosition[1] = sead::Vector2i(1280, 720);
}

Renderer::CreateArg::~CreateArg() {}

void Renderer::CreateArg::setDisplayInfo(s32 index, const sead::Vector2i& size,
                                         const sead::Vector2i& position) {
    index = u32(index) < 2 ? index : 0;
    mDisplaySize[index] = size;
    mDisplayPosition[index] = position;
}

// NON_MATCHING: register allocation and scheduling only. The allocation calls, the display setup
// loop and the flag updates compute the same values, but the compiler spills the first heap
// argument, materialises the constants in a different order and selects the two flag values with
// the condition and operands of the conditional select swapped.
void Renderer::initialize(const CreateArg& arg, sead::Heap* heap1, sead::Heap* heap2) {
    mDisplayListNumPerLayer = static_cast<u8>(arg.mNumDisplayListsPerLayer);

    mLayers.tryAllocBuffer(arg.mNumLayers, heap1, 8);
    mLayerJobs.tryAllocBuffer(mLayers.size(), heap1, 8);
    mSubLayerJobs.tryAllocBuffer(mLayers.size(), heap1, 8);
    mGpuLayerJobs.tryAllocBuffer(mLayers.size(), heap1, 8);

    if (arg.mDLBufferSize != 0 && arg.mDLBufferCount != 0)
        mRenderDLBuffer.initialize(arg.mDLBufferSize, arg.mDLBufferSize2, 0x1000,
                                   arg.mDLBufferCount, heap1, heap2);

    mMultiSampleType = arg.mMultiSampleType;

    mRenderDisplays.tryAllocBuffer(arg.mNumDisplays, heap1, 8);

    if ((arg.mFlags & 2) == 0)
        mFlags |= 0x8000;
    else
        mFlags &= ~0x8000;

    if ((arg.mFlags & 1) == 0)
        mFlags |= 0x10;
    else
        mFlags &= ~0x10;

    for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++) {
        RenderDisplay* display = new (heap1, 8) RenderDisplay();
        const sead::SafeString name(cDisplayNames[i]);
        const s32 index = i < 2 ? i : 0;
        display->initialize(i, name, arg.mDisplaySize[index], arg.mDisplayPosition[index],
                            arg.mFrameBuffers[index], mLayers.size(), mDisplayListNumPerLayer,
                            (arg.mFlags & 1) == 0, heap1);
        if (arg.mDLBufferSize != 0)
            display->mRenderDLBuffer = &mRenderDLBuffer;
        mRenderDisplays[i] = display;
    }

    mLayers.fill(nullptr);

    for (auto& callback : mCallbacks)
        callback = nullptr;

    for (s32 i = 0; i < 4; i++) {
        const u32 size =
            i < 3 ? static_cast<u32>(mLayers.size() + 5) : static_cast<u32>(mLayers.size());
        mJobQueues[i].initialize(size, heap1);
        mJobQueues[i].clear();
    }

    detail::RootNode::setNodeMeta(this, "Icon = DRAW");
}

Renderer::~Renderer() {
    for (auto& layer : mLayers) {
        if (layer != nullptr) {
            delete layer;
            layer = nullptr;
        }
    }

    for (auto& queue : mJobQueues)
        queue.clear();

    mLayers.freeBuffer();
    mLayerJobs.freeBuffer();
    mSubLayerJobs.freeBuffer();
    mGpuLayerJobs.freeBuffer();

    for (auto& display : mRenderDisplays)
        delete display;

    mRenderDisplays.freeBuffer();
}

// NON_MATCHING: register allocation and scheduling only. The clear/free/allocate calls, the layer
// loops, the controller and the flag updates compute the same values, but the compiler keeps the
// argument and the critical section in different registers, shapes the frame-buffer-free loop
// differently and orders a few stores differently.
void Renderer::calc(bool param) {
    mCriticalSection.lock();

    bool anyRendering = false;
    for (Layer* layer : mLayers) {
        if (layer == nullptr || !(layer->mFlags & 0x20))
            continue;

        mFlags |= 1;

        u16 flags = layer->mFlags;
        if (flags & 0x800) {
            flags &= 0xffef;
            anyRendering = true;
            layer->mFlags = flags;
        }
        layer->mFlags = flags & 0xffdf;
    }

    if (mFlags & 1) {
        if (mLayers.size() != 0 && anyRendering) {
            for (Layer* layer : mLayers) {
                if (layer != nullptr && !(layer->mFlags & 0x800))
                    layer->mFlags |= 0x10;
            }
        }
        mFlags &= ~1;
    }

    if (mRenderDisplays.size() != 0) {
        for (RenderDisplay* display : mRenderDisplays) {
            u32 flags = display->mFlags;
            if (mFlags & 4)
                flags |= 0x40;
            else
                flags &= ~0x40;
            display->mFlags = flags;

            display->calc();

            if (display->mFlags & 0x100) {
                display->mFlags &= ~0x100;
                mFlags |= 0x10;
            }
        }

        bool freeFrameBuffer = (mFlags & 0x10) != 0;
        for (RenderDisplay* display : mRenderDisplays) {
            if ((mFlags & 0x8000) && freeFrameBuffer)
                display->freeFrameBuffer();
            freeFrameBuffer = (mFlags & 0x10) != 0;
        }

        RenderDisplay* const* displays = mRenderDisplays.getBufferPtr();
        if (freeFrameBuffer && (mFlags & 0x8000)) {
            for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++) {
                RenderDisplay* other = nullptr;
                if (i != 0 && (mFlags & 8))
                    other = displays[0];
                const s32 depthTarget = (mFlags & 0x20) ? mDepthTargetIndex : -1;
                displays[i]->allocFrameBuffer(static_cast<MultiSampleType>(mMultiSampleType), other,
                                              mColorFormat, mColorTargetIndex, mDepthFormat,
                                              depthTarget, (mFlags >> 11) & 1, (mFlags >> 13) & 1);
            }
        }
    }

    sead::Controller* controller = nullptr;
    if (mDebugCameraState == 1) {
        controller = mController;
        if (controller != nullptr) {
            if (!(mDebugCameraToggleFlag & 1)) {
                mDebugCameraToggleTimer = 0;
            } else if (controller->getTrigMask() & 0x20) {
                mDebugCameraToggleTimer =
                    mDebugCameraToggleTimer > 0 ? 0 : mDebugCameraToggleTimer + 1;
            }
        }
    }

    for (Layer* layer : mLayers) {
        if (layer == nullptr)
            continue;

        layer->mDisplayMask = 0;
        if (layer->mFlags & 2)
            layer->calc_(controller, mDebugCameraToggleTimer, (mDebugCameraToggleFlag >> 1) & 1);
    }

    if (mDebugCameraState == 0 && mDebugCameraToggled != 0)
        mDebugCameraToggled = 0;

    RenderDisplay* const* displays = mRenderDisplays.getBufferPtr();
    for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++) {
        RenderDisplay* display = displays[i];
        u32 flags = display->mFlags;
        if (mFlags & 0x400)
            flags |= 0x80;
        else
            flags &= ~0x80;
        display->mFlags = flags;

        display->clear();
        display->mViewport = display->mFrameBufferViewport;

        const s32 target = mDisplayMode == 1 ? (display->mIndex == 0 ? 1 : 0) : display->mIndex;
        if (!(display->mFlags & 1)) {
            for (Layer* layer : mLayers) {
                if (layer == nullptr || !layer->isRenderingEnabled())
                    continue;

                s32 displayType = layer->mForcedDisplayType;
                if (displayType == 0xff)
                    displayType = layer->mDisplayType;
                if (static_cast<s32>(static_cast<s8>(displayType)) == target) {
                    display->pushBack(layer);
                    layer->mDisplayMask |= 1 << i;
                }
            }
        }

        u32 displayFlags = display->mFlags;
        if (mFlags & 2)
            displayFlags &= ~8;
        else
            displayFlags |= 8;
        display->mFlags = displayFlags;
    }

    const bool clear = (mFlags & 0x300) == 0x100 && param;
    if (clear)
        mFlags |= 0x4000;
    else
        mFlags &= ~0x4000;
    mRenderDLBuffer.clear(clear);

    mFlags = (mFlags & ~0x110) | 0x100;
    mFrameCount++;

    for (auto& queue : mJobQueues) {
        queue.clear();
        for (u32 core = 0; core < sead::CoreInfo::getNumCores(); core++)
            queue.setGranularity(core, mJobGranularity);
    }

    mCriticalSection.unlock();
}

// NON_MATCHING: register allocation and scheduling only. The four display-list arrays are built,
// filled and sorted with the same calls and the same buckets, but the compiler emits bounds
// checks for the buffer accesses, schedules the default member stores of the arrays and the
// spilled boolean argument differently.
void Renderer::calcCommand(bool param1, u32 param2) {
    if (mFrameCount % mCalcInterval != 0)
        return;
    if (mState != 1)
        return;

    sead::FixedPtrArray<LayerJob, 256> dlList[4];

    if (mRenderDisplays.size() != 0) {
        if (param1) {
            for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++) {
                if (!(param2 & (1u << i)))
                    continue;

                sead::FixedPtrArray<LayerJob, 256> list;
                mRenderDisplays[i]->calcDL(&list);

                for (s32 j = 0; j < list.size(); j++) {
                    LayerJob* job = list[j];
                    u32 bucket;
                    if (job->mIndex > mJobIndexThirdQueueMax)
                        bucket = job->mIndex <= mJobIndexSecondQueueMax ? 1 : 0;
                    else
                        bucket = 2;
                    dlList[bucket].pushBack(job);
                }
            }
        } else {
            for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++) {
                if (param2 & (1u << i))
                    mRenderDisplays[i]->calcDL(nullptr);
            }
        }
    }

    if (param1) {
        for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++)
            mRenderDisplays[i]->calcGPU(&dlList[3]);
    }

    for (s32 i = 0; i < 4; i++) {
        dlList[i].heapSort(LayerJob::compare);
        for (s32 j = 0; j < dlList[i].size(); j++)
            mJobQueues[i].enque(dlList[i][j]);
    }
}

void Renderer::postCalcCommand() {
    if (mState == 1) {
        RenderDisplay** displays = mRenderDisplays.getBufferPtr();
        for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++)
            displays[i]->sortDL();
    }

    Layer** layers = mLayers.getBufferPtr();
    for (u32 i = 0, n = static_cast<u32>(mLayers.size()); i < n; i++) {
        Layer* layer = layers[i];
        if (layer != nullptr)
            layer->postCalcCommand_();
    }
}

void Renderer::calcGPU(bool param) const {
    if (mFrameCount % mCalcInterval != 0)
        return;
    if (mState != 1)
        return;
    if (param)
        return;

    RenderDisplay* const* displays = mRenderDisplays.getBufferPtr();
    for (u32 i = 0, n = static_cast<u32>(mRenderDisplays.size()); i < n; i++)
        displays[i]->calcGPU(nullptr);
}

// NON_MATCHING: register allocation and scheduling only. The same display is selected, the same
// display-list calls are made and the shader mode is written the same way, but the compiler keeps
// the draw context and the argument in different registers.
bool Renderer::draw(DrawContext* drawContext, s32 index) const {
    if (mFrameCount % mCalcInterval != 0)
        return false;

    if (mState != 1) {
        getRenderDisplay(index)->draw(drawContext);
    } else {
        u32 flags = mFlags;
        if (flags & 0x40) {
            flags &= ~0x40;
            mFlags = flags;
            getRenderDisplay(index)->destroyDisplayList();
            flags = mFlags;
        }

        RenderDisplay* display = getRenderDisplay(index);
        display->callDisplayList(drawContext, (flags >> 8) & 1);
        // The original stores the raw value 4 in the shader mode field, which has no enumerator.
        drawContext->mShaderMode = static_cast<ShaderMode>(4);
    }

    getRenderDisplay(index)->copyScanOutBuffer_();
    return true;
}

}  // namespace agl::lyr
