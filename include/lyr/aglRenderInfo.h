#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Utils/Types.h"
#include "lyr/aglFrameworkType.h"

namespace sead {
class Camera;
class Projection;
class Viewport;
}  // namespace sead

namespace agl {
class DrawContext;
class RenderBuffer;
}  // namespace agl

namespace agl::lyr {

class Layer;

/// Describes the render pass currently in progress.
class RenderInfo {
public:
    RenderInfo(DrawContext* drawContext, s32 displayIndex, FrameworkType frameworkType,
               const RenderBuffer* frameBuffer, bool enable, const Layer* layer);
    RenderInfo(DrawContext* drawContext, s32 displayIndex, const RenderBuffer* frameBuffer);

    const RenderBuffer* getFrameBuffer() const;
    void bindFrameBufferAndApplyViewport(DrawContext* drawContext) const;

    DrawContext* getDrawContext() const { return mDrawContext; }
    s32 getDisplayIndex() const { return mDisplayIndex; }
    s32 getRenderStep() const { return mRenderStep; }
    /// Sets the index of the render step that is being drawn; see RenderDisplay::calcLayerDL_().
    void setRenderStep(s32 render_step) { mRenderStep = render_step; }
    /// The rendering framework this pass belongs to.
    FrameworkType getFrameworkType() const { return mFrameworkType; }

private:
    friend class Layer;

    s32 mRenderStep;                   // 0x00
    FrameworkType mFrameworkType;      // 0x04
    u8 mDisplayIndex;                  // 0x08
    u8 _09[0x7];                       // 0x09
    const RenderBuffer* mFrameBuffer;  // 0x10
    const Layer* mLayer;               // 0x18
    s32 mOrder;                        // 0x20
    sead::Camera* mCamera;             // 0x28
    sead::Projection* mProjection;     // 0x30
    const sead::Viewport* mViewport;   // 0x38
    bool mEnable;                      // 0x40
    u8 _41[0x7];                       // 0x41
    DrawContext* mDrawContext;         // 0x48
};
KSYS_CHECK_SIZE_NX150(RenderInfo, 0x50);

}  // namespace agl::lyr
