#pragma once

#include <basis/seadTypes.h>
#include "KingSystem/Graphics/aglLightPrePass.h"

namespace sead {
class Heap;
namespace hostio {
class Context;
class PropertyEvent;
}  // namespace hostio
}  // namespace sead

namespace agl {
class DrawContext;
}

namespace agl::lght {

/// Abstract interface of the user light managers that store the lights of one light type.
/// The type info and the light manager vtable come from the base declared in LightPrePass.
template <typename Context, typename CallbackArg>
class LightPrePassLightMgrBase : public LightPrePass::LightPrePassLightMgrBase {
public:
    virtual void initialize(LightPrePass* lightPrePass, s32 lightMax, s32 viewNum,
                            sead::Heap* heap) override = 0;
    virtual void destroy() override = 0;
    virtual void calc() override = 0;
    virtual s32 calcView(s32 viewIndex, const Context& context, s32 bufferIndex) override = 0;
    virtual void updateGPU() const override = 0;
    virtual void updateViewGPU(s32 viewIndex, const Context& context) const override = 0;
    virtual void draw(agl::DrawContext* drawContext, s32 viewIndex, const Context& context,
                      CallbackArg& callbackArg) const override = 0;
    virtual void drawDebug(agl::DrawContext* drawContext, s32 viewIndex,
                           const Context& context) const override = 0;
    virtual void drawDebugTest(agl::DrawContext* drawContext, s32 viewIndex,
                               const Context& context) const override = 0;
    virtual s32 getLightType() const override = 0;
    virtual sead::SafeString getLabel() const override = 0;
    virtual void setValidNum(s32 num) override = 0;
    virtual s32 getValidNum() const override = 0;
    virtual s32 getLightMax() const override = 0;
    virtual s32 getDrawLightNum(s32 viewIndex) const override = 0;
    virtual void enableLight(s32 index, bool enabled) override = 0;
    virtual bool isLightEnabled(s32 index) const override = 0;
    virtual void setVisible(s32 index, s32 viewIndex, bool visible) override = 0;
    virtual void setVisibleDirect(s32 index, u32 visible) override = 0;
    virtual void setVisibleAll(s32 index, bool visible) override = 0;
    virtual bool isVisible(s32 index, s32 viewIndex) const override = 0;
    virtual void genMessage(sead::hostio::Context* context) override = 0;
    virtual void listenPropertyEvent(const sead::hostio::PropertyEvent* event) override = 0;
};

}  // namespace agl::lght
