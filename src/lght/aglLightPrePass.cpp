#include "KingSystem/Graphics/aglLightPrePass.h"

#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>

#include "common/aglDrawContext.h"
#include "driver/aglNVNMgr.h"
#include "lght/aglLightPrePassLightMgr.h"
#include "lght/aglLightPrePassLightMgrBase.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::lght {

void LightPrePass::setUserLightMgr(
    s32 index, agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* light_mgr) {
    mUserLightMgrs[index] = light_mgr;
}

void LightPrePass::updateGPU() const {
    mPointLightMgr->updateGPU();
    mSpotLightMgr->updateGPU();
    mProjLightMgr->updateGPU();

    const agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
        mUserLightMgrs.getBufferPtr();
    const u32 num = static_cast<u32>(mUserLightMgrs.size());
    for (u32 i = 0; i != num; ++i) {
        if (light_mgrs[i])
            light_mgrs[i]->updateGPU();
    }
}

// NON_MATCHING: identical logic; the view address fields of the uniform block are loaded and
// combined into the temporary GPU address that flushCPUCache() is given in a different order.
void LightPrePass::updateViewGPU(s32 viewIndex) const {
    Context& context = getContext(viewIndex);
    agl::UniformBlock& ubo = context.mUniformBlock;

    ubo.dcbz(0);

    // The uniform block holds the view-projection matrix, then the view matrix and its inverse,
    // followed by the projection terms the light shaders reconstruct the view-space position with.
    ubo.setData_(ubo.mGpuAddr, 0, &context.mViewProjMatrix, 0, 4);
    ubo.setData_(ubo.mGpuAddr, 1, &context.mViewFrustum.mViewMatrix, 0, 3);
    ubo.setData_(ubo.mGpuAddr, 2, &context.mViewFrustum.mInvViewMatrix, 0, 3);

    {
        sead::Vector4f param(context.mViewFrustum.mNearDistance, context.mDepthLength,
                             context.mInvDepthLength, context.mDepthScale);
        ubo.setData_(ubo.mGpuAddr, 3, &param, 0, 1);
    }
    {
        sead::Vector4f param(context.mFovyAspect,
                             context.mDepthSign * context.mViewFrustum.mTanHalfFovy,
                             context.mProjOffsetX, context.mProjOffsetY);
        ubo.setData_(ubo.mGpuAddr, 3, &param, 1, 1);
    }
    {
        sead::Vector4f param(mSpecularPowerScale > 0.0f ? 1.0f / mSpecularPowerScale : 0.0f, 0.0f,
                             0.0f, 0.0f);
        ubo.setData_(ubo.mGpuAddr, 3, &param, 2, 1);
    }

    const agl::GPUMemAddrBase addr(ubo.mMemAddr, ubo.mViewIndex * ubo.mViewStride * ubo.mStride);
    addr.flushCPUCache(ubo.mSize);

    mPointLightMgr->updateViewGPU(viewIndex, context);
    mSpotLightMgr->updateViewGPU(viewIndex, context);
    mProjLightMgr->updateViewGPU(viewIndex, context);

    const agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
        mUserLightMgrs.getBufferPtr();
    const u32 num = static_cast<u32>(mUserLightMgrs.size());
    for (u32 i = 0; i != num; ++i) {
        if (light_mgrs[i])
            light_mgrs[i]->updateViewGPU(viewIndex, context);
    }
}

// NON_MATCHING: identical logic; the stores that set up the render buffer size of the light buffer
// follow a different order and the three branches keep the context and the light buffer address in
// different registers.
TextureData* LightPrePass::createLightBuffer_(DrawContext* drawContext, s32 viewIndex, u32 width,
                                              u32 height, bool clear,
                                              bool use_main_allocator) const {
    Context& context = getContext(viewIndex);

    const f32 width_f = static_cast<f32>(width);
    const f32 height_f = static_cast<f32>(height);
    context.mRenderBuffer.setVirtualSize(sead::Vector2f(width_f, height_f));
    context.mState |= Context::State_BufferCreated;
    context.mRenderBuffer.setPhysicalArea(
        sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width_f, height_f)));

    // The light buffer is allocated from the main texture memory allocator only when the caller
    // asks for it.
    const auto allocate_type =
        static_cast<utl::DynamicTextureAllocator::AllocateType>(use_main_allocator ? 0 : 1);

    RenderTargetColor* second_color_target = nullptr;

    if (mFlags & Flag_Hdr) {
        if (mFlags & Flag_SecondBuffer) {
            context.mLightBufferTextureData = utl::DynamicTextureAllocator::instance()->allocArray(
                drawContext, sead::SafeString("light_prepass_light_buffer"),
                TextureFormat::cTextureFormat_R11_G11_B10_float, width, height, 2, 1, nullptr,
                allocate_type, true, false);
            context.mLightBufferSampler.applyTextureData(*context.mLightBufferTextureData);
            context.mColorTarget0.applyTextureData(*context.mLightBufferTextureData, 0, 0);
            context.mColorTarget1.applyTextureData(*context.mLightBufferTextureData, 0, 1);
            second_color_target = &context.mColorTarget1;
        } else {
            context.mLightBufferTextureData = utl::DynamicTextureAllocator::instance()->allocArray(
                drawContext, sead::SafeString("light_prepass_light_buffer"),
                TextureFormat::cTextureFormat_R11_G11_B10_float, width, height, 1, 1, nullptr,
                allocate_type, true, false);
            context.mLightBufferSampler.applyTextureData(*context.mLightBufferTextureData);
            context.mColorTarget0.applyTextureData(*context.mLightBufferTextureData, 0, 0);
        }
    } else {
        context.mLightBufferTextureData = utl::DynamicTextureAllocator::instance()->allocArray(
            drawContext, sead::SafeString("light_prepass_light_buffer"),
            TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, width, height, 1, 1, nullptr,
            allocate_type, true, false);
        context.mLightBufferSampler.applyTextureData(*context.mLightBufferTextureData);
        context.mColorTarget0.applyTextureData(*context.mLightBufferTextureData);
    }

    context.mRenderBuffer.setRenderTargetColor(0, &context.mColorTarget0);
    context.mRenderBuffer.setRenderTargetColor(1, second_color_target);

    markLightBufferChanged_();

    if (clear)
        clearLightBuffer(drawContext, viewIndex);

    return context.mLightBufferTextureData;
}

void LightPrePass::clearLightBuffer(DrawContext* drawContext, s32 viewIndex) const {
    Context& context = getContext(viewIndex);

    // The lights are depth-tested against the depth target of the view when the depth test is on.
    context.mRenderBuffer.setRenderTargetDepth((mFlags & Flag_DepthTest) ? &context.mDepthTarget :
                                                                           nullptr);
    context.mRenderBuffer.bind(drawContext);

    {
        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(drawContext, context.mRenderBuffer);
    }

    if ((mFlags & (Flag_Hdr | Flag_SecondBuffer)) == (Flag_Hdr | Flag_SecondBuffer)) {
        context.mRenderBuffer.clear(drawContext, 0, sead::FrameBuffer::cColor,
                                    sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
        context.mRenderBuffer.clear(drawContext, 1, sead::FrameBuffer::cColor,
                                    sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
    } else {
        context.mRenderBuffer.clear(drawContext, sead::FrameBuffer::cColor,
                                    sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
    }

    markLightBufferChanged_();
}

// NON_MATCHING: identical logic; the test of the light type mask is missing the redundant byte
// truncations the original emits, so every bit test takes one instruction fewer.
void LightPrePass::drawDebug(DrawContext* drawContext, s32 viewIndex) const {
    if (!(mFlags & (Flag_DrawDebug | Flag_DrawDebugTest)))
        return;

    Context& context = getContext(viewIndex);

    // The debug shapes are drawn without blending.
    sead::GraphicsContext graphics_context;
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(drawContext);

    if (mFlags & Flag_DrawDebug) {
        if (isLightTypeEnabled(mPointLightMgr->getLightType()))
            mPointLightMgr->drawDebug(drawContext, viewIndex, context);
        if (isLightTypeEnabled(mSpotLightMgr->getLightType()))
            mSpotLightMgr->drawDebug(drawContext, viewIndex, context);
        if (isLightTypeEnabled(mProjLightMgr->getLightType()))
            mProjLightMgr->drawDebug(drawContext, viewIndex, context);

        const agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
            mUserLightMgrs.getBufferPtr();
        const u32 num = static_cast<u32>(mUserLightMgrs.size());
        for (u32 i = 0; i != num; ++i) {
            if (light_mgrs[i])
                light_mgrs[i]->drawDebug(drawContext, viewIndex, context);
        }
    }

    if (mFlags & Flag_DrawDebugTest) {
        if (isLightTypeEnabled(mPointLightMgr->getLightType()))
            mPointLightMgr->drawDebugTest(drawContext, viewIndex, context);
        if (isLightTypeEnabled(mSpotLightMgr->getLightType()))
            mSpotLightMgr->drawDebugTest(drawContext, viewIndex, context);
        if (isLightTypeEnabled(mProjLightMgr->getLightType()))
            mProjLightMgr->drawDebugTest(drawContext, viewIndex, context);

        const agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
            mUserLightMgrs.getBufferPtr();
        const u32 num = static_cast<u32>(mUserLightMgrs.size());
        for (u32 i = 0; i != num; ++i) {
            if (light_mgrs[i])
                light_mgrs[i]->drawDebugTest(drawContext, viewIndex, context);
        }
    }
}

void LightPrePass::release(s32 viewIndex) const {
    Context& context = getContext(viewIndex);

    if (context.mLightBufferTextureData != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mLightBufferTextureData);
        context.mLightBufferTextureData = nullptr;
        markLightBufferChanged_();
    }

    // A light buffer that is not being drawn with is released when the light pre-pass of the view
    // is finished; otherwise it is dropped right away.
    if (context.mState & Context::State_InUse)
        context.mState &=
            ~(Context::State_BufferCreated | Context::State_ReleasePending | Context::State_InUse);
    else
        context.mState |= Context::State_ReleasePending;
}

void LightPrePass::setPointLight(s32 index, const sead::Vector3f& position, f32 radius,
                                 const sead::Color4f& diffuse, f32 damp, bool enable,
                                 const sead::Color4f& specular, f32 specularSize) {
    PointLightMgr* mgr = castLightMgr_<PointLightMgr>(mPointLightMgr);
    PointLight* light = mgr->getLight(index);

    light->mPosition = position;
    light->mRadius = radius;
    light->mDiffuse = diffuse;
    light->mDamp = damp;
    light->mSpecularSize = specularSize;

    // Bit 1 of mEnabled is the enable flag of the light itself; bit 0 belongs to the manager. A
    // point light is always visible in every view.
    if (enable) {
        light->mEnabled |= 2;
        light->mVisibleFlags = ~0u;
        light->mSpecular = specular;
    } else {
        light->mEnabled &= ~2;
        light->mVisibleFlags = ~0u;
    }
}

}  // namespace agl::lght
