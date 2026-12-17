#include "driver/aglGraphicsDriverMgr.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "common/aglDisplayList.h"
#include "common/aglDrawContext.h"

namespace agl::driver {
SEAD_SINGLETON_DISPOSER_IMPL(GraphicsDriverMgr)

GraphicsDriverMgr::GraphicsDriverMgr() {
    mDefaultCommandBuffer = nullptr;
    mDevice = nullptr;
}

GraphicsDriverMgr::~GraphicsDriverMgr() = default;

void GraphicsDriverMgr::initialize_(sead::Heap* heap) {
    mDefaultCommandBuffer = new (heap, 8) DisplayList();
}

void GraphicsDriverMgr::dumpInfo() const {}

void GraphicsDriverMgr::waitDrawDone() const {
    agl::DrawContext draw_context;
    draw_context.setCommandBufferTemporary();
    waitDrawDone(&draw_context);
}

void GraphicsDriverMgr::waitDrawDone(agl::DrawContext*) const {}

void GraphicsDriverMgr::setPointLimits(agl::DrawContext*, f32, f32) const {}

void GraphicsDriverMgr::setPointSize(agl::DrawContext* draw_context, f32 point_size) const {
    nvnCommandBufferSetPointSize(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                 point_size);
}

void GraphicsDriverMgr::setLineWidth(agl::DrawContext* draw_context, f32 line_width) const {
    nvnCommandBufferSetLineWidth(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                 line_width);
}

}  // namespace agl::driver
