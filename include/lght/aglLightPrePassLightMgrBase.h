#pragma once

#include <basis/seadTypes.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>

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
class LightPrePass;

/// Abstract interface of the managers that store the lights of one light type.
template <typename Context, typename CallbackArg>
class LightPrePassLightMgrBase : public sead::hostio::Node {
    SEAD_RTTI_BASE(LightPrePassLightMgrBase)
public:
    virtual void initialize(LightPrePass* lightPrePass, s32 lightMax, s32 viewNum,
                            sead::Heap* heap) = 0;
    virtual void destroy() = 0;
    virtual void calc() = 0;
    virtual s32 calcView(s32 viewIndex, const Context& context, s32 bufferIndex) = 0;
    virtual void updateGPU() const = 0;
    virtual void updateViewGPU(s32 viewIndex, const Context& context) const = 0;
    virtual void draw(agl::DrawContext* drawContext, s32 viewIndex, const Context& context,
                      CallbackArg& callbackArg) const = 0;
    virtual void drawDebug(agl::DrawContext* drawContext, s32 viewIndex,
                           const Context& context) const = 0;
    virtual void drawDebugTest(agl::DrawContext* drawContext, s32 viewIndex,
                               const Context& context) const = 0;
    virtual s32 getLightType() const = 0;
    virtual sead::SafeString getLabel() const = 0;
    virtual void setValidNum(s32 num) = 0;
    virtual s32 getValidNum() const = 0;
    virtual s32 getLightMax() const = 0;
    virtual s32 getDrawLightNum(s32 viewIndex) const = 0;
    virtual void enableLight(s32 index, bool enabled) = 0;
    virtual bool isLightEnabled(s32 index) const = 0;
    virtual void setVisible(s32 index, s32 viewIndex, bool visible) = 0;
    virtual void setVisibleDirect(s32 index, u32 visible) = 0;
    virtual void setVisibleAll(s32 index, bool visible) = 0;
    virtual bool isVisible(s32 index, s32 viewIndex) const = 0;
    virtual void genMessage(sead::hostio::Context* context) = 0;
    virtual void listenPropertyEvent(const sead::hostio::PropertyEvent* event) = 0;

protected:
    LightPrePass* mLightPrePass = nullptr;  // 0x08
};

}  // namespace agl::lght
