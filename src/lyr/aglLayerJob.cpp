#include "lyr/aglLayerJob.h"

#include "common/aglDrawContext.h"
#include "lyr/aglLayer.h"
#include "lyr/aglRenderDL.h"
#include "lyr/aglRenderDLBuffer.h"
#include "lyr/aglRenderDisplay.h"

namespace agl::lyr {

LayerJob::LayerJob() : mType(Draw), mLayer(nullptr), mRenderDisplay(nullptr), mIndex(0) {}

LayerJob::~LayerJob() {}

void LayerJob::initialize(Type type, const Layer* layer, sead::Heap* heap) {
    mType = type;
    mLayer = layer;

    switch (type) {
    case Draw:
        setName("Layer(Draw)");
        break;
    case SubDraw:
        setName("Layer(SubDraw)");
        break;
    case Begin:
        setName("Layer(Begin)");
        break;
    case End:
        setName("Layer(End)");
        break;
    case GPUCalc:
        setName("Layer(GPUCalc)");
        break;
    }
}

void LayerJob::finalize() {
    mLayer = nullptr;
}

void LayerJob::pushBackTo(const RenderDisplay* display, s32 index, sead::PtrArray<LayerJob>* list) {
    mRenderDisplay = display;
    mIndex = index;

    if (list)
        list->pushBack(this);
    else
        invoke();
}

// NON_MATCHING: the stack frame and callee-saved register layout differ; the generated body is
// otherwise identical.
void LayerJob::invoke() {
    if (!mLayer && (mType == Draw || mType == GPUCalc))
        return;

    RenderDLBuffer* buffer = mRenderDisplay->mRenderDLBuffer;
    DrawContext drawContext;

    switch (mType) {
    case Draw:
        mRenderDisplay->calcLayerDL_(&drawContext, mLayer, mLayer->mOrder * 0x102 + 0xffff);
        break;
    case SubDraw:
        mRenderDisplay->calcSubLayerDL_(&drawContext, mLayer, mLayer->mOrder * 0x102 + 0xffff);
        break;
    case Begin: {
        s32 result = buffer->begin(&drawContext, "agl::lyr::Renderer::begin", 0);
        mRenderDisplay->beginDraw_(&drawContext);
        RenderDL* render_dl = buffer->end(&drawContext, result);
        mRenderDisplay->pushBackDL_(&drawContext, render_dl, nullptr);
        break;
    }
    case End: {
        s32 result = buffer->begin(&drawContext, "agl::lyr::Renderer::end", 0x201ff);
        mRenderDisplay->endDraw_(&drawContext);
        RenderDL* render_dl = buffer->end(&drawContext, result);
        mRenderDisplay->pushBackDL_(&drawContext, render_dl, nullptr);
        break;
    }
    case GPUCalc:
        mRenderDisplay->calcGPU_(&drawContext, mLayer, mLayer->mOrder + 1);
        break;
    }
}

s32 LayerJob::compare(const LayerJob* a, const LayerJob* b) {
    return b->mIndex - a->mIndex;
}

}  // namespace agl::lyr
