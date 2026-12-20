#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Graphics/aglLightPrePass.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "common/aglGPUMemAddr.h"
#include "detail/aglUniformBlock.h"
#include "lght/aglLightPrePassLightMgrBase.h"

namespace sead {
class Heap;
namespace hostio {
class Context;
class PropertyEvent;
}  // namespace hostio
}  // namespace sead

namespace agl {
class DrawContext;
class ShaderProgram;
}  // namespace agl

namespace agl::lght {
class LightPrePass;

/// Manages the lights of one light type, including their per-view GPU data.
template <typename Light, typename Context, typename CallbackArg>
class LightPrePassLightMgr : public LightPrePassLightMgrBase<Context, CallbackArg> {
    // The original's type info chains through the interface declared in LightPrePass, which is the
    // base of the typed light manager interface.
    using Base = LightPrePass::LightPrePassLightMgrBase;

    SEAD_RTTI_OVERRIDE(LightPrePassLightMgr, Base)

public:
    void initialize(LightPrePass* lightPrePass, s32 lightMax, s32 viewNum,
                    sead::Heap* heap) override;
    void destroy() override;
    void calc() override;
    s32 calcView(s32 viewIndex, const Context& context, s32 bufferIndex) override;
    void updateGPU() const override;
    void updateViewGPU(s32 viewIndex, const Context& context) const override;
    void draw(agl::DrawContext* drawContext, s32 viewIndex, const Context& context,
              CallbackArg& callbackArg) const override;
    void drawDebug(agl::DrawContext* drawContext, s32 viewIndex,
                   const Context& context) const override;
    void drawDebugTest(agl::DrawContext* drawContext, s32 viewIndex,
                       const Context& context) const override;
    void setValidNum(s32 num) override;
    s32 getValidNum() const override;
    s32 getLightMax() const override;
    s32 getDrawLightNum(s32 viewIndex) const override;
    void enableLight(s32 index, bool enabled) override;
    bool isLightEnabled(s32 index) const override;
    void setVisible(s32 index, s32 viewIndex, bool visible) override;
    void setVisibleDirect(s32 index, u32 visible) override;
    void setVisibleAll(s32 index, bool visible) override;
    bool isVisible(s32 index, s32 viewIndex) const override;
    void genMessage(sead::hostio::Context* context) override;
    void listenPropertyEvent(const sead::hostio::PropertyEvent* event) override;

    /// Sets up the light-type specific resources needed before the lights are created.
    virtual void initPrepareImpl_(sead::Heap* heap) = 0;
    /// Initializes one light of this manager's light type.
    virtual void initImpl_(Light& light, sead::Heap* heap) = 0;
    /// Declares the uniform block layout shared by every light view.
    virtual void initViewUboImpl_(agl::UniformBlock* ubo, sead::Heap* heap) = 0;
    /// Releases the light-type specific data of one light.
    virtual void destroyImpl_(Light& light) {}
    /// Releases the light-type specific resources after all lights were destroyed.
    virtual void destroyFinishImpl_() = 0;
    virtual void calcPrepareImpl_() {}
    virtual void calcImpl_(Light& light) {}
    virtual bool calcViewImpl_(Light& light, s32 viewIndex, const Context& context) = 0;
    virtual void updateGpuPrepareImpl_() const {}
    virtual void updateGpuImpl_(const Light& light) const {}
    virtual void updateViewGpuPrepareImpl_(s32 viewIndex, const Context& context) const {}
    virtual void updateViewGpuImpl_(const Light& light, s32 viewIndex,
                                    const Context& context) const {}
    /// Copies one light's data into the uniform block of one view.
    virtual void updateUBO_(const Light& light, s32 viewIndex, const Context& context) const = 0;
    virtual void drawPrepareImpl_(s32 viewIndex, const Context& context,
                                  CallbackArg& callbackArg) const {}
    virtual void drawImpl_(agl::DrawContext* drawContext, const Light& light, s32 viewIndex,
                           const Context& context, CallbackArg& callbackArg) const = 0;
    virtual void drawDebugImpl_(agl::DrawContext* drawContext, const Light& light, s32 viewIndex,
                                const Context& context) const = 0;
    virtual void drawDebugTestImpl_(agl::DrawContext* drawContext, const Light& light,
                                    s32 viewIndex, const Context& context) const {}
    virtual void genMessagePrepareImpl_(sead::hostio::Context* context) {}
    virtual void genMessageImpl_(sead::hostio::Context* context, Light& light, s32 index) = 0;
    virtual void listenPropertyEventPrepareImpl_(const sead::hostio::PropertyEvent* event) {}
    virtual void listenPropertyEventImpl_(const sead::hostio::PropertyEvent* event, Light& light,
                                          s32 index) {}

private:
    friend class LightPrePass;

    Light* getLight(u32 index) {
        return index < static_cast<u32>(mLights.size()) ? &mLights[index] : mLights.getBufferPtr();
    }
    const Light* getLight(u32 index) const {
        return index < static_cast<u32>(mLights.size()) ? &mLights[index] : mLights.getBufferPtr();
    }

    u32* getDrawLightNumRef(s32 viewIndex) {
        return static_cast<u32>(viewIndex) < static_cast<u32>(mDrawLightNum.size()) ?
                   &mDrawLightNum[viewIndex] :
                   mDrawLightNum.getBufferPtr();
    }
    const u32* getDrawLightNumRef(s32 viewIndex) const {
        return static_cast<u32>(viewIndex) < static_cast<u32>(mDrawLightNum.size()) ?
                   &mDrawLightNum[viewIndex] :
                   mDrawLightNum.getBufferPtr();
    }

    sead::Buffer<Light> mLights;      // 0x10
    u32 mValidNum = 0;                // 0x20
    sead::Buffer<u32> mDrawLightNum;  // 0x28
};

// NON_MATCHING: identical logic; the compiler inlines the light array allocation
// (sead::Buffer::tryAllocBuffer) here instead of keeping it as a call, and the per-light GPU
// buffer loops differ only in instruction scheduling and register allocation.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::initialize(LightPrePass* lightPrePass,
                                                                   s32 lightMax, s32 viewNum,
                                                                   sead::Heap* heap) {
    this->mLightPrePass = lightPrePass;
    mValidNum = 0;

    initPrepareImpl_(heap);

    mLights.tryAllocBuffer(lightMax, heap, 8);

    if (viewNum >= 1)
        mDrawLightNum.tryAllocBuffer(viewNum, heap, 8);

    if (mLights.size() == 0)
        return;

    Light* lights = mLights.getBufferPtr();
    const u32 lightNum = static_cast<u32>(mLights.size());
    agl::UniformBlock* declared = nullptr;
    for (u64 i = 0; i != lightNum; ++i) {
        Light& light = lights[i];
        if (viewNum >= 1) {
            light.mUbos = new (heap, 8, std::nothrow) typename Light::Ubo[viewNum];
            if (light.mUbos)
                light.mViewNum = viewNum;
        }

        setVisibleAll(i, true);
        initImpl_(light, heap);

        typename Light::Ubo* ubos = light.mUbos;
        const u32 uboNum = light.mViewNum;
        for (u64 v = 0; v != uboNum; ++v) {
            agl::UniformBlock& block = ubos[v].mBlock;
            if (declared == nullptr) {
                initViewUboImpl_(&block, heap);
                declared = &block;
            } else {
                block.declare(*declared);
            }
            block.create(heap, 2, 1);
        }
    }
}

// NON_MATCHING: identical logic; the light and GPU buffer teardown loops differ only in
// instruction scheduling and register allocation.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::destroy() {
    Light* lights = mLights.getBufferPtr();
    const u32 lightNum = static_cast<u32>(mLights.size());
    for (u64 i = 0; i != lightNum; ++i) {
        Light& light = lights[i];

        typename Light::Ubo* ubo = light.mUbos;
        u64 num = light.mViewNum;
        for (u64 v = 0; v != num; ++v, ++ubo)
            ubo->mBlock.destroy();

        destroyImpl_(light);

        if (light.mUbos) {
            delete[] light.mUbos;
            light.mUbos = nullptr;
            light.mViewNum = 0;
        }
    }

    mDrawLightNum.freeBuffer();
    mLights.freeBuffer();
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::calc() {
    if (mValidNum == 0)
        return;

    calcPrepareImpl_();

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return;

    Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i) {
        if (isLightEnabled(i))
            calcImpl_(*light);
        ++light;
    }
}

// NON_MATCHING: identical logic; the clamp of the valid light count is compiled to a branch
// instead of a conditional select, and the per-light loop's light and uniform block pointer
// temporaries are allocated differently.
template <typename Light, typename Context, typename CallbackArg>
s32 LightPrePassLightMgr<Light, Context, CallbackArg>::calcView(s32 viewIndex,
                                                                const Context& context,
                                                                s32 bufferIndex) {
    u32* drawLightNum = getDrawLightNumRef(viewIndex);
    *drawLightNum = 0;

    if (mValidNum == 0)
        return 0;

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return 0;

    const u8 bufferIndex8 = static_cast<u8>(bufferIndex);
    Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i, ++light) {
        if (!isLightEnabled(i))
            continue;

        const bool enabled = calcViewImpl_(*light, viewIndex, context);
        typename Light::Ubo* ubo = getLight(i)->getUbo(viewIndex);

        // A set bit 0 marks the light as invalid for the update/draw passes.
        if (enabled)
            ubo->mFlag &= ~1;
        else
            ubo->mFlag |= 1;

        if (!enabled)
            continue;

        typename Light::Ubo* target = light->getUbo(viewIndex);
        target->mBlock.mViewIndex = bufferIndex8;
        const agl::GPUMemAddrBase addr(target->mBlock.mMemAddr, target->mBlock.mViewStride *
                                                                    bufferIndex8 *
                                                                    target->mBlock.mStride);
        target->mBlock.mGpuAddr = addr.getAlignmentAddress();
        ++*drawLightNum;
    }

    return *drawLightNum;
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::updateGPU() const {
    if (mValidNum == 0)
        return;

    updateGpuPrepareImpl_();

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return;

    const Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i) {
        if (isLightEnabled(i))
            updateGpuImpl_(*light);
        ++light;
    }
}

// NON_MATCHING: identical logic; the per-light loop indexes the light array with a running
// byte offset and a wider comparison in the original, and the uniform block pointer temporaries
// are allocated differently.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::updateViewGPU(
    s32 viewIndex, const Context& context) const {
    if (mValidNum == 0)
        return;

    if (*getDrawLightNumRef(viewIndex) == 0)
        return;

    updateViewGpuPrepareImpl_(viewIndex, context);

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return;

    const Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i, ++light) {
        if (!isLightEnabled(i))
            continue;
        if (!isVisible(i, viewIndex))
            continue;

        const typename Light::Ubo* ubo = getLight(i)->getUbo(viewIndex);
        if (ubo->mFlag & 1)
            continue;

        updateViewGpuImpl_(*light, viewIndex, context);
        updateUBO_(*light, viewIndex, context);

        const typename Light::Ubo* target = light->getUbo(viewIndex);
        const agl::GPUMemAddrBase addr(target->mBlock.mMemAddr, target->mBlock.mViewStride *
                                                                    target->mBlock.mViewIndex *
                                                                    target->mBlock.mStride);
        addr.flushCPUCache(target->mBlock.mSize);
    }
}

// NON_MATCHING: identical logic; the per-light loop indexes the light array with a running
// byte offset and a wider comparison in the original, and the uniform block pointer temporaries
// are allocated differently.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::draw(agl::DrawContext* drawContext,
                                                             s32 viewIndex, const Context& context,
                                                             CallbackArg& callbackArg) const {
    if (mValidNum == 0)
        return;

    if (*getDrawLightNumRef(viewIndex) == 0)
        return;

    drawPrepareImpl_(viewIndex, context, callbackArg);

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return;

    const Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i, ++light) {
        if (!isLightEnabled(i))
            continue;
        if (!isVisible(i, viewIndex))
            continue;

        const typename Light::Ubo* ubo = getLight(i)->getUbo(viewIndex);
        if (ubo->mFlag & 1)
            continue;

        drawImpl_(drawContext, *light, viewIndex, context, callbackArg);
    }
}

// NON_MATCHING: identical logic; the per-light loop indexes the light array with a running
// byte offset and a wider comparison in the original, and the uniform block pointer temporaries
// are allocated differently.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::drawDebug(agl::DrawContext* drawContext,
                                                                  s32 viewIndex,
                                                                  const Context& context) const {
    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return;

    const Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i, ++light) {
        if (!isLightEnabled(i))
            continue;
        if (!isVisible(i, viewIndex))
            continue;

        const typename Light::Ubo* ubo = getLight(i)->getUbo(viewIndex);
        if (ubo->mFlag & 1)
            continue;

        drawDebugImpl_(drawContext, *light, viewIndex, context);
    }
}

// NON_MATCHING: identical logic; the per-light loop indexes the light array with a running
// byte offset and a wider comparison in the original, and the uniform block pointer temporaries
// are allocated differently.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::drawDebugTest(
    agl::DrawContext* drawContext, s32 viewIndex, const Context& context) const {
    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    if (num == 0)
        return;

    const Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i, ++light) {
        if (!isLightEnabled(i))
            continue;
        if (!isVisible(i, viewIndex))
            continue;

        const typename Light::Ubo* ubo = getLight(i)->getUbo(viewIndex);
        if (ubo->mFlag & 1)
            continue;

        drawDebugTestImpl_(drawContext, *light, viewIndex, context);
    }
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::setValidNum(s32 num) {
    mValidNum = num;
}

template <typename Light, typename Context, typename CallbackArg>
s32 LightPrePassLightMgr<Light, Context, CallbackArg>::getValidNum() const {
    return mValidNum;
}

template <typename Light, typename Context, typename CallbackArg>
s32 LightPrePassLightMgr<Light, Context, CallbackArg>::getLightMax() const {
    return mLights.size();
}

template <typename Light, typename Context, typename CallbackArg>
s32 LightPrePassLightMgr<Light, Context, CallbackArg>::getDrawLightNum(s32 viewIndex) const {
    return *getDrawLightNumRef(viewIndex);
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::enableLight(s32 index, bool enabled) {
    Light* light = getLight(index);
    light->mEnabled = enabled ? light->mEnabled | 1 : light->mEnabled & ~1;
}

template <typename Light, typename Context, typename CallbackArg>
bool LightPrePassLightMgr<Light, Context, CallbackArg>::isLightEnabled(s32 index) const {
    return getLight(index)->mEnabled & 1;
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::setVisible(s32 index, s32 viewIndex,
                                                                   bool visible) {
    Light* light = getLight(index);
    const u32 mask = 1u << viewIndex;
    if (visible)
        light->mVisibleFlags |= mask;
    else
        light->mVisibleFlags &= ~mask;
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::setVisibleDirect(s32 index, u32 visible) {
    getLight(index)->mVisibleFlags = visible;
}

// NON_MATCHING: identical logic; the expansion of the visibility flag is scheduled before the
// bounds check of the light lookup instead of after it.
template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::setVisibleAll(s32 index, bool visible) {
    getLight(index)->mVisibleFlags = visible ? ~0u : 0u;
}

template <typename Light, typename Context, typename CallbackArg>
bool LightPrePassLightMgr<Light, Context, CallbackArg>::isVisible(s32 index, s32 viewIndex) const {
    return (getLight(index)->mVisibleFlags >> viewIndex) & 1;
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::genMessage(sead::hostio::Context* context) {
    // The original formats the light range label and discards it.
    {
        sead::FormatFixedSafeString<256> name("Min=0, Max=%d", mLights.size() - 1);
    }

    genMessagePrepareImpl_(context);

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i) {
        sead::FormatFixedSafeString<256> group("GroupHeader = %d", i);
        genMessageImpl_(context, *light, i);
        ++light;
    }
}

template <typename Light, typename Context, typename CallbackArg>
void LightPrePassLightMgr<Light, Context, CallbackArg>::listenPropertyEvent(
    const sead::hostio::PropertyEvent* event) {
    listenPropertyEventPrepareImpl_(event);

    u32 num = mValidNum;
    if (static_cast<u32>(mLights.size()) < num)
        num = mLights.size();
    Light* light = mLights.getBufferPtr();
    for (u32 i = 0; i != num; ++i) {
        listenPropertyEventImpl_(event, *light, i);
        ++light;
    }
}

/// The manager that stores the point lights of a light pre-pass. Its light type specific stages
/// are declared by the code that implements them.
class LightPrePass::PointLightMgr
    : public LightPrePassLightMgr<LightPrePass::PointLight, LightPrePass::Context,
                                  LightPrePass::CallbackArg> {
    using Base = LightPrePassLightMgr<LightPrePass::PointLight, LightPrePass::Context,
                                      LightPrePass::CallbackArg>;

    SEAD_RTTI_OVERRIDE(PointLightMgr, Base)

public:
    void initPrepareImpl_(sead::Heap* heap) override;
    void initImpl_(LightPrePass::PointLight& light, sead::Heap* heap) override;
    void initViewUboImpl_(agl::UniformBlock* ubo, sead::Heap* heap) override;
    void destroyFinishImpl_() override;
    bool calcViewImpl_(LightPrePass::PointLight& light, s32 view_index,
                       const LightPrePass::Context& context) override;
    void updateUBO_(const LightPrePass::PointLight& light, s32 view_index,
                    const LightPrePass::Context& context) const override;
    void drawImpl_(agl::DrawContext* draw_context, const LightPrePass::PointLight& light,
                   s32 view_index, const LightPrePass::Context& context,
                   LightPrePass::CallbackArg& callback_arg) const override;
    void drawDebugImpl_(agl::DrawContext* draw_context, const LightPrePass::PointLight& light,
                        s32 view_index, const LightPrePass::Context& context) const override;
    void drawDebugTestImpl_(agl::DrawContext* draw_context, const LightPrePass::PointLight& light,
                            s32 view_index, const LightPrePass::Context& context) const override;
    void genMessageImpl_(sead::hostio::Context* context, LightPrePass::PointLight& light,
                         s32 index) override;
    s32 getLightType() const override;
    sead::SafeString getLabel() const override;

private:
    /// The attribute the point light volume is drawn with.
    agl::VertexAttribute mVertexAttribute;  // 0x38
    /// The program the point light volume is drawn with.
    agl::ShaderProgram* mShaderProgram = nullptr;  // 0x218
    u8 _220[0x20];                                 // 0x220
};

/// The manager that stores the spot lights of a light pre-pass.
class LightPrePass::SpotLightMgr
    : public LightPrePassLightMgr<LightPrePass::SpotLight, LightPrePass::Context,
                                  LightPrePass::CallbackArg> {
    using Base = LightPrePassLightMgr<LightPrePass::SpotLight, LightPrePass::Context,
                                      LightPrePass::CallbackArg>;

    SEAD_RTTI_OVERRIDE(SpotLightMgr, Base)

public:
    void initPrepareImpl_(sead::Heap* heap) override;
    void initImpl_(LightPrePass::SpotLight& light, sead::Heap* heap) override;
    void initViewUboImpl_(agl::UniformBlock* ubo, sead::Heap* heap) override;
    void destroyImpl_(LightPrePass::SpotLight& light) override;
    void destroyFinishImpl_() override;
    bool calcViewImpl_(LightPrePass::SpotLight& light, s32 view_index,
                       const LightPrePass::Context& context) override;
    void updateUBO_(const LightPrePass::SpotLight& light, s32 view_index,
                    const LightPrePass::Context& context) const override;
    void drawImpl_(agl::DrawContext* draw_context, const LightPrePass::SpotLight& light,
                   s32 view_index, const LightPrePass::Context& context,
                   LightPrePass::CallbackArg& callback_arg) const override;
    void drawDebugImpl_(agl::DrawContext* draw_context, const LightPrePass::SpotLight& light,
                        s32 view_index, const LightPrePass::Context& context) const override;
    void genMessageImpl_(sead::hostio::Context* context, LightPrePass::SpotLight& light,
                         s32 index) override;
    s32 getLightType() const override;
    sead::SafeString getLabel() const override;

private:
    u8 _38[0x08];  // 0x38
    /// The attribute the spot light volume is drawn with.
    agl::VertexAttribute mVertexAttribute;  // 0x40
    /// The program the spot light volume is drawn with.
    agl::ShaderProgram* mShaderProgram = nullptr;  // 0x220
    u8 _228[0x20];                                 // 0x228
};

/// The manager that stores the projected lights of a light pre-pass.
class LightPrePass::ProjLightMgr
    : public LightPrePassLightMgr<LightPrePass::ProjLight, LightPrePass::Context,
                                  LightPrePass::CallbackArg> {
    using Base = LightPrePassLightMgr<LightPrePass::ProjLight, LightPrePass::Context,
                                      LightPrePass::CallbackArg>;

    SEAD_RTTI_OVERRIDE(ProjLightMgr, Base)

public:
    void initPrepareImpl_(sead::Heap* heap) override;
    void initImpl_(LightPrePass::ProjLight& light, sead::Heap* heap) override;
    void initViewUboImpl_(agl::UniformBlock* ubo, sead::Heap* heap) override;
    void destroyImpl_(LightPrePass::ProjLight& light) override;
    void destroyFinishImpl_() override;
    bool calcViewImpl_(LightPrePass::ProjLight& light, s32 view_index,
                       const LightPrePass::Context& context) override;
    void updateUBO_(const LightPrePass::ProjLight& light, s32 view_index,
                    const LightPrePass::Context& context) const override;
    void drawImpl_(agl::DrawContext* draw_context, const LightPrePass::ProjLight& light,
                   s32 view_index, const LightPrePass::Context& context,
                   LightPrePass::CallbackArg& callback_arg) const override;
    void drawDebugImpl_(agl::DrawContext* draw_context, const LightPrePass::ProjLight& light,
                        s32 view_index, const LightPrePass::Context& context) const override;
    void genMessageImpl_(sead::hostio::Context* context, LightPrePass::ProjLight& light,
                         s32 index) override;
    s32 getLightType() const override;
    sead::SafeString getLabel() const override;
    void listenPropertyEventImpl_(const sead::hostio::PropertyEvent* event,
                                  LightPrePass::ProjLight& light, s32 index) override;

private:
    /// The attribute the projected light volume is drawn with.
    agl::VertexAttribute mVertexAttribute;  // 0x38
    /// The program the projected light volume is drawn with.
    agl::ShaderProgram* mShaderProgram = nullptr;  // 0x218
    u8 _220[0x20];                                 // 0x220
};

}  // namespace agl::lght
