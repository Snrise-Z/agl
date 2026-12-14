#include "lyr/aglRenderInfo.h"

#include <gfx/seadCamera.h>
#include <gfx/seadProjection.h>
#include <gfx/seadViewport.h>

#include "common/aglDrawContext.h"
#include "common/aglRenderBuffer.h"
#include "lyr/aglLayer.h"

namespace agl::lyr {

RenderInfo::RenderInfo(DrawContext* drawContext, s32 displayIndex, FrameworkType frameworkType,
                       const RenderBuffer* frameBuffer, bool enable, const Layer* layer)
    : mRenderStep(-1), mFrameworkType(frameworkType), mDisplayIndex(displayIndex),
      mFrameBuffer(frameBuffer), mLayer(layer), mOrder(0), mCamera(nullptr), mProjection(nullptr),
      mViewport(nullptr), mEnable(enable), mDrawContext(drawContext) {
    mOrder = mLayer->mOrder;
    mCamera = mLayer->getRenderCamera();
    mProjection = mLayer->getRenderProjection();
    mViewport = &mLayer->mRenderViewport;
    mEnable = mEnable & ~((mLayer->mFlags >> 2) & 1);
}

RenderInfo::RenderInfo(DrawContext* drawContext, s32 displayIndex, const RenderBuffer* frameBuffer)
    : mRenderStep(0), mFrameworkType(FrameworkType::Main), mDisplayIndex(displayIndex),
      mFrameBuffer(frameBuffer), mLayer(nullptr), mOrder(-1), mCamera(nullptr),
      mProjection(nullptr), mViewport(nullptr), mEnable(true), mDrawContext(drawContext) {}

const RenderBuffer* RenderInfo::getFrameBuffer() const {
    return mFrameBuffer;
}

void RenderInfo::bindFrameBufferAndApplyViewport(DrawContext* drawContext) const {
    mFrameBuffer->bind(drawContext);
    mViewport->apply(drawContext, *mFrameBuffer);
}

}  // namespace agl::lyr
