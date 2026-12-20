#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadPtrArray.h>
#include <gfx/seadColor.h>
#include <gfx/seadFrameBuffer.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglDisplayList.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureEnum.h"
#include "lyr/aglFrameworkType.h"
#include "utility/aglAtomicPtrArray.h"

namespace sead {
class Heap;
}  // namespace sead

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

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
    /// Allocates this display's render targets. `other` is the display whose textures are shared;
    /// when it is null, the display allocates its own textures.
    void allocFrameBuffer(MultiSampleType multiSampleType, RenderDisplay* other,
                          TextureFormat colorFormat, int colorTarget, TextureFormat depthFormat,
                          int depthTarget, bool flag1, bool flag2);

    void pushBack(Layer* layer);
    void erase(Layer* layer);

    void sortDL() const;
    /// Submits the display lists that the layers recorded this frame; copy_display_lists copies
    /// them into the display's own storage first.
    void callDisplayList(DrawContext* drawContext, bool copy_display_lists) const;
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

    /// Sets the size of the frame buffer; the next calc() recalculates the render targets for it.
    void setFrameBufferSize(const sead::Vector2f& size) {
        mFrameBufferSize = size;
        mFlags |= 0x200;
    }

    void calcLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void calcSubLayerDL_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void calcGPU_(DrawContext* drawContext, const Layer* layer, s32 order) const;
    void beginDraw_(DrawContext* drawContext) const;
    void endDraw_(DrawContext* drawContext) const;
    void pushBackDL_(DrawContext* drawContext, RenderDL* renderDL, const Layer* layer) const;
    void drawLayerDirect_(DrawContext* drawContext, const Layer* layer,
                          FrameworkType frameworkType) const;
    void drawRenderStep_(DrawContext* drawContext, const Layer* layer, u32 render_step_flags,
                         FrameworkType frameworkType, bool record, s32 index) const;

private:
    friend class LayerJob;
    friend class Renderer;

    /// Selects which of a layer's render steps drawRenderStep_() records into a display list.
    enum RenderStepFlag : u32 {
        /// Record the render steps that the GPU calculation pass draws; they are skipped
        /// otherwise.
        cRenderStepFlag_IncludeGPUCalc = 1 << 0,
        /// Record the render steps that depend on the other render steps.
        cRenderStepFlag_Dependent = 1 << 1,
        /// Record the render steps that do not depend on the other render steps; those steps are
        /// recorded by calcSubLayerDL_() when the layer's display lists are split.
        cRenderStepFlag_Independent = 1 << 2,
    };

    void resetFrameBufferSize_(const sead::Vector2f& size);

    u8 mIndex;  // 0x008
    /// Selects how the frame's display lists are submitted; see callDisplayList().
    u8 mDrawMode;         // 0x009
    u8 _0a[0x10 - 0x0a];  // 0x00a
    /// The render buffer that this display renders into.
    agl::RenderBuffer* mRenderBuffer;  // 0x010
    /// The multisampled color texture that the render buffer renders into, or null when no frame
    /// buffer was allocated.
    TextureData* mColorTexture;  // 0x018
    /// The depth texture that the render buffer renders into, or null when no frame buffer was
    /// allocated.
    TextureData* mDepthTexture;  // 0x020
    /// The color texture descriptor used when the frame buffer is shared with another display.
    TextureData mColorTextureData;  // 0x028
    /// The depth texture descriptor used when the frame buffer is shared with another display.
    TextureData mDepthTextureData;   // 0x150
    RenderTargetColor mColorTarget;  // 0x278
    RenderTargetDepth mDepthTarget;  // 0x3f0
    /// The color target that the scan out buffer renders into.
    mutable RenderTargetColor mScanOutTarget;  // 0x568
    /// The buffer that copies the resolved image to the display buffer.
    mutable RenderBuffer mScanOutBuffer;  // 0x6e0
    /// The texture the multisampled color texture is resolved into, or null when there is none.
    TextureData* mResolvedTexture;  // 0x748
    /// The resolve texture descriptor used when the frame buffer is shared with another display.
    TextureData mResolvedTextureData;  // 0x750
    /// The render target the resolve pass draws into.
    mutable RenderTargetColor mResolvedTarget;  // 0x878
    /// The size of the frame buffer; set by resetFrameBufferSize_().
    sead::Vector2f mFrameBufferSize;         // 0x9f0
    RenderDLBuffer* mRenderDLBuffer;         // 0x9f8
    sead::LogicalFrameBuffer* mFrameBuffer;  // 0xa00
    sead::Viewport mFrameBufferViewport;     // 0xa08
    sead::Viewport mViewport;                // 0xa30
    /// Rendering flags; bit 1 enables the shuffled layer order, bit 2 marks an allocated frame
    /// buffer, bit 8 requests a clear after a frame buffer resize, bit 9 requests the frame
    /// buffer size to be recalculated and bit 10 marks that the scan out buffer was filled.
    mutable u32 mFlags;  // 0xa58
    u8 _a5c[4];          // 0xa5c
    /// The layers that are drawn in this display, in draw order.
    sead::PtrArray<Layer> mLayerArray;  // 0xa60
    /// The begin and end layer jobs of this display.
    sead::Buffer<LayerJob> mLayerJobs;  // 0xa70
    /// The buffers the display clears before drawing; see sead::FrameBuffer::ClearFlag.
    u32 mClearFlag;             // 0xa80
    sead::Color4f mClearColor;  // 0xa84
    f32 mClearDepth;            // 0xa94
    u32 mClearStencil;          // 0xa98
    /// Set when the frame buffer geometry was copied to the render buffer; the next draw clears
    /// the frame buffer and resets the flag.
    mutable bool mFrameBufferResized;  // 0xa9c
    u8 _a9d[0xaa0 - 0xa9d];            // 0xa9d
    /// The total size of the display lists that were submitted for the last frame.
    mutable u64 mDisplayListSize;  // 0xaa0
    /// The largest total display list size observed.
    mutable u64 mDisplayListSizeMax;  // 0xaa8
    /// The display lists that the begin/end jobs record into, and that callDisplayList()
    /// records the called display lists into.
    mutable DisplayList mDisplayLists[2];  // 0xab0
    /// The display lists that the layers recorded this frame.
    mutable utl::AtomicPtrArray<RenderDL> mRenderDLArray;  // 0xf70
    /// The storage for the display list copies that callDisplayList() keeps.
    mutable sead::Buffer<RenderDL> mRenderDLPool;  // 0xf80
    /// The display list copies that callDisplayList() submitted.
    mutable utl::AtomicPtrArray<RenderDL> mCalledRenderDLArray;  // 0xf90
    /// The draw method that is invoked before this display is drawn.
    DrawMethod* mBeginDrawMethod;  // 0xfa0
    /// The draw method that is invoked after this display was drawn.
    DrawMethod* mEndDrawMethod;  // 0xfa8
    /// The draw method that is invoked after a display list was pushed back on this display.
    DrawMethod* mPushBackDLMethod;  // 0xfb0
};
KSYS_CHECK_SIZE_NX150(RenderDisplay, 0xfb8);

}  // namespace agl::lyr
