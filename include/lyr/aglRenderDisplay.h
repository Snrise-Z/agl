#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>

#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::lyr {

class Layer;
class LayerJob;
class RenderDL;
class RenderDLBuffer;

/// A render display: owns the frame buffers and display lists of one screen.
class RenderDisplay {
public:
    RenderDisplay();
    virtual ~RenderDisplay();

    void calcDL(sead::PtrArray<LayerJob>* list);
    void calcGPU(sead::PtrArray<LayerJob>* list) const;

    void calcLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void calcSubLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void calcGPU_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void beginDraw_(DrawContext* drawContext) const;
    void endDraw_(DrawContext* drawContext) const;
    void pushBackDL_(DrawContext* drawContext, RenderDL* renderDL, const Layer* layer) const;

private:
    friend class LayerJob;

    u8 _8[0x9f8 - 0x8];               // 0x008
    RenderDLBuffer* mRenderDLBuffer;  // 0x9f8
    u8 _a00[0xfb8 - 0xa00];           // 0xa00
};
KSYS_CHECK_SIZE_NX150(RenderDisplay, 0xfb8);

}  // namespace agl::lyr
