#include "lyr/aglRenderDisplay.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <container/seadBuffer.h>
#include <container/seadPtrArray.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include <random/seadGlobalRandom.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglDisplayList.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglRootNode.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "lyr/aglDrawMethod.h"
#include "lyr/aglLayer.h"
#include "lyr/aglLayerJob.h"
#include "lyr/aglRenderDL.h"
#include "lyr/aglRenderDLBuffer.h"
#include "lyr/aglRenderInfo.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"

namespace agl::lyr {

namespace {

/// The highest job index that is handed to a layer job: the begin job of a display runs first and
/// the end job runs last.
constexpr s32 cMaxJobIndex = 0x7fffffff;

/// The word that destroyDisplayList() writes over a command of a display list that is no longer
/// used.
constexpr u32 cDestroyedCommand = 0xeeeeeeee;

}  // namespace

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

void RenderDisplay::pushBackDL_(DrawContext* drawContext, RenderDL* renderDL,
                                const Layer* layer) const {
    if (!renderDL->isValid())
        return;

    if (layer != nullptr) {
        layer->setLastDisplayListSize(renderDL->getUsedSize());
        renderDL->mLayer = layer;
    } else {
        renderDL->mLayer = nullptr;
    }

    // The display lists of a layer are collected for the next callDisplayList() unless the layer
    // has the flag cleared that all layers are created with.
    if (layer == nullptr || (layer->mFlags & 0x400) != 0)
        mRenderDLArray.pushBack(renderDL);

    if (mPushBackDLMethod == nullptr)
        return;

    // The begin and end callbacks of the two displays use the render steps 0 to 3, so the
    // callback of a display list that was pushed back uses the next one.
    RenderInfo info(drawContext, mIndex, mRenderBuffer);
    info.setRenderStep(4);
    if (mPushBackDLMethod->mFlags & 1)
        mPushBackDLMethod->getCallback()(info);
}

void RenderDisplay::beginDraw_(DrawContext* drawContext) const {
    if (mBeginDrawMethod != nullptr) {
        RenderInfo info(drawContext, mIndex, mRenderBuffer);
        info.setRenderStep(mIndex);
        if (mBeginDrawMethod->mFlags & 1)
            mBeginDrawMethod->getCallback()(info);
    }

    if (mRenderBuffer == nullptr)
        return;

    if (mFlags & 0x80) {
        // The depth buffer is only cleared when the render buffer has one.
        u32 clear_flag = mClearFlag;
        if (mRenderBuffer->getRenderTargetDepth() == nullptr)
            clear_flag &= ~static_cast<u32>(sead::FrameBuffer::cDepth);

        mRenderBuffer->bind(drawContext);
        mRenderBuffer->fastClear(drawContext, 0, clear_flag, mClearColor, mClearDepth,
                                 mClearStencil, mViewport, true);
    } else {
        mViewport.apply(drawContext, *mRenderBuffer);
    }

    if (mFrameBufferResized)
        mFrameBufferResized = false;
}

void RenderDisplay::endDraw_(DrawContext* drawContext) const {
    if (mEndDrawMethod == nullptr)
        return;

    RenderInfo info(drawContext, mIndex, mRenderBuffer);
    info.setRenderStep(mIndex + 2);
    if (mEndDrawMethod->mFlags & 1)
        mEndDrawMethod->getCallback()(info);
}

void RenderDisplay::drawLayerDirect_(DrawContext* drawContext, const Layer* layer,
                                     FrameworkType frameworkType) const {
    {
        const RenderInfo info(drawContext, mIndex, frameworkType, mRenderBuffer, (mFlags >> 3) & 1,
                              layer);
        if (mRenderBuffer != nullptr)
            layer->mRenderViewport.apply(drawContext, *mRenderBuffer);

        layer->preDrawImpl(info);
        layer->clearColor_(info);
    }

    {
        RenderInfo info(drawContext, mIndex, frameworkType, mRenderBuffer, (mFlags >> 3) & 1,
                        layer);
        const s32 num_render_steps = layer->getRenderStepNum();
        info.setRenderStep(0);
        while (info.getRenderStep() < num_render_steps) {
            // A layer that is drawn directly draws all of its render steps in order: the
            // original asks whether the step depends on the other render steps and then draws it
            // either way.
            layer->isRenderStepNoDependency(info.getRenderStep());
            layer->drawRenderStep_(info);
            info.setRenderStep(info.getRenderStep() + 1);
        }
    }

    {
        const RenderInfo info(drawContext, mIndex, frameworkType, mRenderBuffer, (mFlags >> 3) & 1,
                              layer);
        layer->drawDebugInfo_(info);
        layer->postDrawImpl(info);
    }
}

// NON_MATCHING: the two render step flag tests are evaluated inside the render step loop and
// combined with a comparison instead of the boolean comparison of the original, and the empty
// display list name is kept in a register instead of being reloaded for every render step; the
// same render steps are recorded into the same display lists at the same indices.
void RenderDisplay::drawRenderStep_(DrawContext* drawContext, const Layer* layer,
                                    u32 render_step_flags, FrameworkType frameworkType, bool record,
                                    s32 index) const {
    RenderInfo info(drawContext, mIndex, frameworkType, mRenderBuffer, (mFlags >> 3) & 1, layer);

    const s32 num_render_steps = layer->getRenderStepNum();
    info.setRenderStep(0);

    const bool draw_dependent = (render_step_flags & cRenderStepFlag_Dependent) != 0;
    const bool draw_independent = (render_step_flags & cRenderStepFlag_Independent) != 0;

    for (; info.getRenderStep() < num_render_steps; info.setRenderStep(info.getRenderStep() + 1)) {
        // The render steps that the layer calculates on the GPU are recorded by calcGPU_().
        const bool is_gpu_calc = (render_step_flags & cRenderStepFlag_IncludeGPUCalc) == 0 &&
                                 layer->isRenderStepGPUCalc(info.getRenderStep());
        const bool is_independent = layer->isRenderStepNoDependency(info.getRenderStep());
        if (is_gpu_calc)
            continue;
        // The render steps that do not depend on the other render steps are drawn when
        // cRenderStepFlag_Independent is set, all other render steps when
        // cRenderStepFlag_Dependent is set.
        const bool draw_step =
            (!draw_dependent || is_independent) == (draw_independent && is_independent);
        if (!draw_step)
            continue;

        if (record) {
            const s32 dl_index = mRenderDLBuffer->begin(
                drawContext, sead::SafeString(sead::SafeString::cEmptyString),
                index + info.getRenderStep());
            layer->drawRenderStep_(info);
            if (dl_index != -1) {
                RenderDL* render_dl = mRenderDLBuffer->end(drawContext, dl_index);
                pushBackDL_(drawContext, render_dl, layer);
            }
        } else {
            layer->drawRenderStep_(info);
        }
    }
}

// NON_MATCHING: the render step flags and the empty display list name are materialized at
// different points of the function and the registers are picked differently, so the instructions
// do not line up; the same calls are made in the same order with the same arguments.
void RenderDisplay::calcLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const {
    // A display either records a whole layer into one display list, or splits the layer into a
    // display list for the pre-draw pass, one per render step and one for the debug information
    // and the post-draw pass.
    const bool is_split = (mFlags & 0x800) != 0;

    s32 pre_draw_index = -1;
    s32 whole_layer_index = -1;
    if (is_split)
        pre_draw_index = mRenderDLBuffer->begin(
            drawContext, sead::SafeString(sead::SafeString::cEmptyString), order);
    else
        whole_layer_index = mRenderDLBuffer->begin(
            drawContext, sead::SafeString(sead::SafeString::cEmptyString), order);

    {
        const RenderInfo info(drawContext, mIndex, FrameworkType::Main, mRenderBuffer,
                              (mFlags >> 3) & 1, layer);
        if (mRenderBuffer != nullptr)
            layer->mRenderViewport.apply(drawContext, *mRenderBuffer);

        layer->preDrawImpl(info);
        layer->clearColor_(info);
    }

    if (pre_draw_index != -1) {
        RenderDL* render_dl = mRenderDLBuffer->end(drawContext, pre_draw_index);
        pushBackDL_(drawContext, render_dl, layer);
    }

    // The render steps that do not depend on the other render steps are handed to the sub-layer
    // job of the layer when the render steps are split.
    const u32 render_step_flags = is_split && (mFlags & 0x40) != 0 ?
                                      cRenderStepFlag_Dependent :
                                      cRenderStepFlag_Dependent | cRenderStepFlag_Independent;
    drawRenderStep_(drawContext, layer, render_step_flags, FrameworkType::Main, is_split,
                    order + 1);

    s32 post_draw_index = -1;
    if (is_split)
        post_draw_index =
            mRenderDLBuffer->begin(drawContext, sead::SafeString(sead::SafeString::cEmptyString),
                                   layer->getRenderStepNum() + order + 1);

    {
        const RenderInfo info(drawContext, mIndex, FrameworkType::Main, mRenderBuffer,
                              (mFlags >> 3) & 1, layer);
        layer->drawDebugInfo_(info);
        layer->postDrawImpl(info);
    }

    if (post_draw_index != -1) {
        RenderDL* render_dl = mRenderDLBuffer->end(drawContext, post_draw_index);
        pushBackDL_(drawContext, render_dl, layer);
    }

    if (whole_layer_index != -1) {
        RenderDL* render_dl = mRenderDLBuffer->end(drawContext, whole_layer_index);
        pushBackDL_(drawContext, render_dl, layer);
    }
}

void RenderDisplay::calcSubLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const {
    // Only the displays whose render steps are split have a sub-layer display list.
    if ((mFlags & 0x840) != 0x840)
        return;

    drawRenderStep_(drawContext, layer, cRenderStepFlag_Independent, FrameworkType::Main, true,
                    order + 1);
}

void RenderDisplay::calcGPU_(DrawContext* drawContext, const Layer* layer, s32 order) const {
    const s32 dl_index = mRenderDLBuffer->begin(
        drawContext, sead::SafeString(sead::SafeString::cEmptyString), order);

    RenderInfo info(drawContext, mIndex, FrameworkType::Main, mRenderBuffer, (mFlags >> 3) & 1,
                    layer);

    const s32 num_render_steps = layer->getRenderStepNum();
    info.setRenderStep(0);
    while (info.getRenderStep() < num_render_steps) {
        if (layer->isRenderStepGPUCalc(info.getRenderStep()))
            layer->drawRenderStep_(info);
        info.setRenderStep(info.getRenderStep() + 1);
    }

    RenderDL* render_dl = mRenderDLBuffer->end(drawContext, dl_index);
    pushBackDL_(drawContext, render_dl, layer);
}

void RenderDisplay::draw(DrawContext* drawContext) const {
    beginDraw_(drawContext);

    for (Layer& layer : mLayerArray)
        drawLayerDirect_(drawContext, &layer, FrameworkType::Main);

    endDraw_(drawContext);

    if (mResolvedTexture == nullptr || mRenderBuffer == nullptr)
        return;

    // Resolve the multisampled colour texture into the resolved texture and draw the result into
    // the display buffer, keeping the render targets of the render buffer untouched.
    mColorTarget.expandAuxBuffer(drawContext);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(drawContext);

    RenderTargetColor* color_target = mRenderBuffer->getRenderTargetColor(0);
    RenderTargetDepth* depth_target = mRenderBuffer->getRenderTargetDepth();
    mRenderBuffer->setRenderTargetColor(0, &mResolvedTarget);
    mRenderBuffer->setRenderTargetDepth(nullptr);
    mRenderBuffer->bind(drawContext);
    mViewport.apply(drawContext, *mRenderBuffer);

    TextureSampler sampler;
    sampler.applyTextureData(mColorTarget);
    utl::ImageFilter2D::drawTextureMSAA(drawContext, sampler, mViewport, sead::Vector2f::ones,
                                        sead::Vector2f::zero);

    mRenderBuffer->setRenderTargetColor(0, color_target);
    mRenderBuffer->setRenderTargetDepth(depth_target);
}

void RenderDisplay::calcDL(sead::PtrArray<LayerJob>* list) {
    // Every layer records its pre-draw display list, its render step display lists and its debug
    // information in one job each; the begin job of the display runs before all layer jobs and its
    // end job runs after all of them.
    s32 min_job_index = cMaxJobIndex;
    for (auto it = mLayerArray.begin(), end = mLayerArray.end(); it != end; ++it) {
        it->calcJobWeight();
        const s32 job_index = it->mJobWeight;
        it->mDrawJob->pushBackTo(this, job_index, list);
        it->mSubDrawJob->pushBackTo(this, job_index - 1, list);
        if (job_index < min_job_index)
            min_job_index = job_index;
    }

    mLayerJobs[0].pushBackTo(this, cMaxJobIndex, list);
    LayerJob* end_job = &mLayerJobs[0];
    if (mLayerJobs.isIndexValid(1))
        end_job = &mLayerJobs[1];
    end_job->pushBackTo(this, min_job_index - 1, list);
}

void RenderDisplay::sortDL() const {
    mRenderDLArray.heapSort(RenderDL::compare);
}

void RenderDisplay::calcGPU(sead::PtrArray<LayerJob>* list) const {
    for (Layer& layer : mLayerArray)
        layer.mGpuCalcJob->pushBackTo(this, layer.mJobWeight, list);
}

void RenderDisplay::callDisplayList(DrawContext* drawContext, bool copy_display_lists) const {
    if (copy_display_lists) {
        mCalledRenderDLArray.clear();
        for (RenderDL& render_dl : mRenderDLArray) {
            if (!render_dl.isValid())
                continue;

            RenderDL* copy = &mRenderDLPool[mCalledRenderDLArray.size()];
            render_dl.copyToRenderDL(copy);
            mCalledRenderDLArray.pushBack(copy);
        }
    }

    // mDrawMode selects how the called display lists are submitted: directly, through the command
    // buffer of the draw context, or recorded into one of the display lists of the display.
    switch (mDrawMode) {
    case 0:
        for (RenderDL& render_dl : mCalledRenderDLArray) {
            render_dl.callDirect(drawContext);
            if (mFlags & 0x1000)
                driver::GraphicsDriverMgr::instance()->waitDrawDone(drawContext);
        }
        break;
    case 1:
        for (RenderDL& render_dl : mCalledRenderDLArray) {
            nvnCommandBufferCallCommands(
                drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer, 1,
                &render_dl.getCommandHandle());
            if (mFlags & 0x1000)
                driver::GraphicsDriverMgr::instance()->waitDrawDone(drawContext);
        }
        break;
    case 2: {
        DisplayList* display_list = &mDisplayLists[mRenderDLBuffer->getDisplayListIndex()];
        DrawContext context;
        context.setCommandBuffer(display_list);
        if (!display_list->beginDisplayList())
            break;

        for (RenderDL& render_dl : mCalledRenderDLArray)
            nvnCommandBufferCallCommands(context.getCommandBuffer()->ToData()->pNvnCommandBuffer, 1,
                                         &render_dl.getCommandHandle());

        display_list->endDisplayList();
        if (display_list->isValid())
            display_list->callDirect(drawContext);
        break;
    }
    }

    if (mFlags & 0x2000)
        driver::GraphicsDriverMgr::instance()->waitDrawDone(drawContext);

    mDisplayListSize = 0;
    for (RenderDL& render_dl : mCalledRenderDLArray)
        mDisplayListSize += render_dl.getUsedSize();
    if (mDisplayListSizeMax < mDisplayListSize)
        mDisplayListSizeMax = mDisplayListSize;
}

void RenderDisplay::destroyDisplayList() const {
    const s32 index =
        static_cast<s32>(sead::GlobalRandom::instance()->getF32() * mRenderDLArray.size());
    RenderDL* render_dl = mRenderDLArray.unsafeAt(index);

    // Overwrite a word of the command memory of the display list with garbage so that the GPU
    // cannot execute it any more.
    const u32 offset = static_cast<u32>(sead::GlobalRandom::instance()->getF32() *
                                        (static_cast<u64>(render_dl->getUsedSize()) >> 2));
    GPUMemAddrBase addr(render_dl->getBuffer(), offset);
    const GPUMemVoidAddr void_addr = addr.getVoidAddr();
    u8* ptr = reinterpret_cast<u8*>(
                  nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(void_addr.mMemoryPool))) +
              void_addr.mAlignmentAddr;
    *reinterpret_cast<u32*>(ptr) = cDestroyedCommand;
    addr.flushCPUCache(sizeof(u32));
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
