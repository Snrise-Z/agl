#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <gfx/seadFrameBuffer.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglTextureEnum.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::lyr {

class DrawMethod;
class Layer;
class LayerJob;
class RenderDL;
class RenderDLBuffer;

/// A render display: owns the frame buffers and display lists of one screen.
///
/// Like Renderer, RenderDisplay is a sead::hostio::Node: its vtable (0x71024c3768) starts with
/// sead::hostio::Node::getNodeClassType() followed by the two destructors, and the deleting
/// destructor that Renderer::~Renderer calls through its vtable is at slot 2.
class RenderDisplay : public sead::hostio::Node {
public:
    RenderDisplay();
    virtual ~RenderDisplay();

    void initialize(s32 index, const sead::SafeString& name, const sead::Vector2i& size,
                    const sead::Vector2i& position, sead::LogicalFrameBuffer* frameBuffer,
                    s32 numLayers, s32 numDisplayListsPerLayer, bool createFrameBuffer,
                    sead::Heap* heap);

    void calcDL(sead::PtrArray<LayerJob>* list);
    void calcGPU(sead::PtrArray<LayerJob>* list) const;

    void calc();
    void clear();
    void freeFrameBuffer();
    void allocFrameBuffer(MultiSampleType multiSampleType, RenderDisplay* other,
                          TextureFormat colorFormat, int colorTarget, TextureFormat depthFormat,
                          int depthTarget, bool flag1, bool flag2);

    void pushBack(Layer* layer);
    void erase(Layer* layer);

    void sortDL() const;
    void callDisplayList(DrawContext* drawContext, bool flag) const;
    void destroyDisplayList() const;
    void copyScanOutBuffer_() const;

    void draw(DrawContext* drawContext) const;

    /// The frame buffer that this display renders into.
    agl::RenderBuffer* getRenderBuffer() const { return mRenderBuffer; }

    /// The logical frame buffer that this display was created with.
    sead::LogicalFrameBuffer* getFrameBuffer() const { return mFrameBuffer; }

    /// Sets the buffers the display clears before it draws a frame; see
    /// sead::FrameBuffer::ClearFlag.
    void setClearFlag(u32 clear_flag) { mClearFlag = clear_flag; }

    void calcLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void calcSubLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void calcGPU_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void beginDraw_(DrawContext* drawContext) const;
    void endDraw_(DrawContext* drawContext) const;
    void pushBackDL_(DrawContext* drawContext, RenderDL* renderDL, const Layer* layer) const;

private:
    friend class LayerJob;
    friend class Renderer;

    u8 mIndex;                               // 0x008
    u8 _9[0x10 - 0x9];                       // 0x009
    agl::RenderBuffer* mRenderBuffer;        // 0x010
    u8 _18[0x9f0 - 0x18];                    // 0x018
    sead::Vector2f mFrameBufferSize;         // 0x9f0
    RenderDLBuffer* mRenderDLBuffer;         // 0x9f8
    sead::LogicalFrameBuffer* mFrameBuffer;  // 0xa00
    sead::Viewport mFrameBufferViewport;     // 0xa08
    sead::Viewport mViewport;                // 0xa30
    u32 mFlags;                              // 0xa58
    u8 _a5c[0xa80 - 0xa5c];                  // 0xa5c
    /// The buffers the display clears before drawing; see sead::FrameBuffer::ClearFlag.
    u32 mClearFlag;          // 0xa80
    u8 _a84[0xfa0 - 0xa84];  // 0xa84
    /// The draw method that is invoked before this display is drawn.
    DrawMethod* mBeginDrawMethod;  // 0xfa0
    /// The draw method that is invoked after this display was drawn.
    DrawMethod* mEndDrawMethod;  // 0xfa8
    /// The draw method that is invoked after a display list was pushed back on this display.
    DrawMethod* mPushBackDLMethod;  // 0xfb0
};
KSYS_CHECK_SIZE_NX150(RenderDisplay, 0xfb8);

}  // namespace agl::lyr
