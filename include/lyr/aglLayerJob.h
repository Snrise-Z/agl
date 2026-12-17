#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <mc/seadJob.h>

#include "KingSystem/Utils/Types.h"
#include "lyr/aglRenderDLBuffer.h"
#include "lyr/aglRenderDisplay.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::lyr {

class Layer;
class RenderDisplay;

/// A background job that builds the display list of a layer.
class LayerJob : public sead::Job {
public:
    enum Type {
        Draw = 0,
        SubDraw = 1,
        Begin = 2,
        End = 3,
        GPUCalc = 4,
    };

    LayerJob();
    virtual ~LayerJob();

    void initialize(Type type, const Layer* layer, sead::Heap* heap);
    void finalize();
    void pushBackTo(const RenderDisplay* display, s32 index, sead::PtrArray<LayerJob>* list);
    void invoke() override;
    static s32 compare(const LayerJob* a, const LayerJob* b);

private:
    friend class Renderer;

    Type mType;                           // 0x18
    const Layer* mLayer;                  // 0x20
    const RenderDisplay* mRenderDisplay;  // 0x28
    s32 mIndex;                           // 0x30
};
KSYS_CHECK_SIZE_NX150(LayerJob, 0x38);

}  // namespace agl::lyr
