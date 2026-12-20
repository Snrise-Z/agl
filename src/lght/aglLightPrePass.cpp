#include "KingSystem/Graphics/aglLightPrePass.h"

#include <cstring>
#include <nvn/nvn.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIOCurve.h>

#include "common/aglDrawContext.h"
#include "detail/aglHalfFloat.h"
#include "detail/aglRootNode.h"
#include "driver/aglNVNMgr.h"
#include "lght/aglLightPrePassLightMgr.h"
#include "lght/aglLightPrePassLightMgrBase.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglTextureDataInitializerRAW.h"

// The parameter curve of the pass is only instantiated by the parameter library, so that its
// out-of-line functions are emitted once.
namespace agl::utl {
extern template class ParameterCurve<2>;
}

namespace agl::lght {

namespace {

/// Evaluates the hostio curve \a curve at \a t. The specialization is called non-virtually so the
/// curve function table lookup is inlined.
inline f32 evaluateCurve(sead::hostio::Curve<f32>& curve, f32 t) {
    return curve.sead::hostio::Curve<f32>::interpolateToF32(t);
}

}  // namespace

// NON_MATCHING: the stores that set up the graphics contexts are scheduled in a different order
// and the two blend equation stores of a target are merged into one; the values are the same.
LightPrePass::LightPrePass()
    : mSpecularPowerCurve("SpecularCurve", "ラフネス対スペキュラ乗数/強度のカーブ", nullptr) {
    detail::RootNode::setNodeMeta(this, "Icon=LIGHT");

    // The first two contexts draw the lights without and with depth testing. The light of every
    // volume is blended onto the light buffer.
    mGraphicsContext0.setDepthTestEnable(false);
    mGraphicsContext0.setDepthWriteEnable(false);
    mGraphicsContext0.setBlendEnable(0, true);
    mGraphicsContext0.setBlendFactor(0,
                                     static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE),
                                     static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE));
    mGraphicsContext0.setBlendEquation(
        0, static_cast<sead::Graphics::BlendEquation>(NVN_BLEND_EQUATION_ADD));
    mGraphicsContext0.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_FRONT));
    mGraphicsContext0.setColorMask(mGraphicsContext0.getColorMask() | 0xf);

    mGraphicsContext1 = mGraphicsContext0;
    mGraphicsContext1.setDepthTestEnable(true);
    mGraphicsContext1.setDepthWriteEnable(false);
    mGraphicsContext1.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_GREATER));

    // The last two contexts additionally draw the second light buffer.
    mGraphicsContext2.setDepthTestEnable(false);
    mGraphicsContext2.setDepthWriteEnable(false);
    mGraphicsContext2.setBlendEnable(0, true);
    mGraphicsContext2.setBlendEnable(1, true);
    mGraphicsContext2.setBlendFactor(0,
                                     static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE),
                                     static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE));
    mGraphicsContext2.setBlendFactor(1,
                                     static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE),
                                     static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE));
    mGraphicsContext2.setBlendEquation(
        0, static_cast<sead::Graphics::BlendEquation>(NVN_BLEND_EQUATION_ADD));
    mGraphicsContext2.setBlendEquation(
        1, static_cast<sead::Graphics::BlendEquation>(NVN_BLEND_EQUATION_ADD));
    mGraphicsContext2.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_FRONT));
    mGraphicsContext2.setColorMask(0xff);

    mGraphicsContext3 = mGraphicsContext2;
    mGraphicsContext3.setDepthTestEnable(true);
    mGraphicsContext3.setDepthWriteEnable(false);
    mGraphicsContext3.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_GREATER));

    InitializeShaderVariationTable_();
}

LightPrePass::~LightPrePass() {
    Context* context = mContexts.getBufferPtr();
    const u64 num_contexts = static_cast<u32>(mContexts.size());
    for (u64 i = 0; i != num_contexts; ++i, ++context)
        context->mUniformBlock.destroy();
    mContexts.freeBuffer();

    mPointLightMgr->destroy();
    delete mPointLightMgr;
    mSpotLightMgr->destroy();
    delete mSpotLightMgr;
    mProjLightMgr->destroy();
    delete mProjLightMgr;

    agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>** const light_mgrs =
        mUserLightMgrs.getBufferPtr();
    const u64 num_mgrs = static_cast<u32>(mUserLightMgrs.size());
    for (u64 i = 0; i != num_mgrs; ++i) {
        if (light_mgrs[i]) {
            light_mgrs[i]->destroy();
            delete light_mgrs[i];
        }
    }
    mUserLightMgrs.freeBuffer();

    mSpecularPowerTexMem.deleteGPUMemBlock();
    mDebugTexturePage.cleanUp();
}

// NON_MATCHING: the light manager arguments and the light type mask are loaded at different
// points, the length of the memset of the user light manager buffer is computed differently and
// the loops keep their state in different registers; the calls and the values stored are the same.
void LightPrePass::initialize(const CreateArg& arg, sead::Heap* heap) {
    const s32 viewNum = arg.mViewNum;
    if (viewNum >= 1)
        mContexts.tryAllocBuffer(viewNum, heap, 8);

    Context* context = mContexts.getBufferPtr();
    const u64 num_contexts = static_cast<u32>(mContexts.size());
    for (u64 i = 0; i != num_contexts; ++i, ++context) {
        context->mLightBufferTextureData = nullptr;
        context->mHasDepthTarget = 0;
        context->mDepthOnly = 0;
        context->mDrawFlags = 0;
        context->mState = 0;

        agl::UniformBlock& ubo = context->mUniformBlock;
        if (i == 0) {
            ubo.startDeclare(4, heap);
            ubo.declare_(agl::UniformBlock::Type_Vec4, 4, 0, 1);
            ubo.declare_(agl::UniformBlock::Type_Vec4, 3, 0, 1);
            ubo.declare_(agl::UniformBlock::Type_Vec4, 3, 0, 1);
            ubo.declare_(agl::UniformBlock::Type_Vec4, 3, 0, 1);
        } else {
            ubo.declare(mContexts[0].mUniformBlock);
        }
        ubo.create(heap, 2, 1);

        context->mGraphicsContext.setDepthTestEnable(false);
        context->mGraphicsContext.setDepthWriteEnable(false);
        context->mGraphicsContext.setBlendEnable(0, false);
        context->mGraphicsContext.setBlendEnable(1, false);
        context->mGraphicsContext.setColorMask(0xff);
        context->mGraphicsContext.setDepthFunc(
            static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
    }

    mPointLightMgr = new (heap) PointLightMgr();
    mSpotLightMgr = new (heap) SpotLightMgr();
    mProjLightMgr = new (heap) ProjLightMgr();

    mPointLightMgr->initialize(this, arg.mPointLightNum, viewNum, heap);
    mSpotLightMgr->initialize(this, arg.mSpotLightNum, viewNum, heap);
    mProjLightMgr->initialize(this, arg.mProjLightNum, viewNum, heap);

    if (arg.mUserLightMgrNum > 0) {
        mUserLightMgrs.tryAllocBuffer(arg.mUserLightMgrNum, heap, 8);
        if (mUserLightMgrs.size() > 0)
            std::memset(mUserLightMgrs.getBufferPtr(), 0, sizeof(void*) * mUserLightMgrs.size());
    }

    mLightTypeMask = 0xff;

    const u8 linear0 = static_cast<u8>((mFlags >> 3) & 1);
    const u8 linear1 = static_cast<u8>((mFlags >> 4) & 1);
    Context* const contexts = mContexts.getBufferPtr();
    const u64 num_views = static_cast<u32>(mContexts.size());
    for (u64 i = 0; i != num_views; ++i) {
        Context& context = contexts[i];
        context.mInputSampler0.mSamplerObject.mMagFilter = linear0;
        context.mInputSampler0.mSamplerObject.mMinFilter = linear0;
        context.mInputSampler0.mSamplerObject.mMipFilter = 0;
        context.mInputSampler0.setDirtyFlag(4);
        context.mInputSampler1.mSamplerObject.mMagFilter = linear1;
        context.mInputSampler1.mSamplerObject.mMinFilter = linear1;
        context.mInputSampler1.mSamplerObject.mMipFilter = 0;
        context.mInputSampler1.setDirtyFlag(4);
    }

    // The specular power texture maps the roughness to the specular power and its intensity. Its
    // curve has six control points per channel.
    mSpecularPowerCurve.getCurveData(0).curveType =
        static_cast<u8>(sead::hostio::CurveType::Hermit2D);
    mSpecularPowerCurve.getCurveData(0).numUse = 6;
    mSpecularPowerCurve.getCurve(0).setCurveType(sead::hostio::CurveType::Hermit2D);
    mSpecularPowerCurve.getCurve(0).setNumUse(6);
    mSpecularPowerCurve.getCurveData(1).curveType =
        static_cast<u8>(sead::hostio::CurveType::Hermit2D);
    mSpecularPowerCurve.getCurveData(1).numUse = 6;
    mSpecularPowerCurve.getCurve(1).setCurveType(sead::hostio::CurveType::Hermit2D);
    mSpecularPowerCurve.getCurve(1).setNumUse(6);
    mSpecularPowerCurve.getCurveData(0).f[0] = 0.0f;
    mSpecularPowerCurve.getCurveData(0).f[1] = 1.0f;
    mSpecularPowerCurve.getCurveData(0).f[2] = -3.083333f;
    mSpecularPowerCurve.getCurveData(0).f[3] = 1.0f;
    mSpecularPowerCurve.getCurveData(0).f[4] = 0.0f;
    mSpecularPowerCurve.getCurveData(0).f[5] = -0.1578947f;
    mSpecularPowerCurve.getCurveData(1).f[0] = 0.0f;
    mSpecularPowerCurve.getCurveData(1).f[1] = 1.0f;
    mSpecularPowerCurve.getCurveData(1).f[2] = -3.083333f;
    mSpecularPowerCurve.getCurveData(1).f[3] = 1.0f;
    mSpecularPowerCurve.getCurveData(1).f[4] = 0.0f;
    mSpecularPowerCurve.getCurveData(1).f[5] = -0.1578947f;
    mSpecularPowerCurveParam0 = sead::Vector2f(120.0f, 0.0f);
    mSpecularPowerCurveParam1 = sead::Vector2f(1.0f, 0.0f);

    mSpecularPowerTexWidth = 0x100;
    mEnableSpecularPowerTex = 1;
    mSpecularPowerTextureData.initialize_(
        agl::TextureType::cTextureType_2D, agl::TextureFormat::cTextureFormat_R16_G16_float,
        mSpecularPowerTexWidth, 1, 1, 1, agl::TextureAttribute(0), agl::MultiSampleType(0), true);

    agl::GPUMemBlock<u8>* memBlock = new (heap, 8) agl::GPUMemBlock<u8>;
    memBlock->allocBuffer_(mSpecularPowerTextureData.getStorageSize(), heap, 0x2000,
                           agl::MemoryAttribute::Default);
    mSpecularPowerTexMem = agl::GPUMemAddrBase(*memBlock, 0);

    updateSpecPowTex_();

    mDebugTexturePage.setUp(viewNum, "LightPrePass", heap);
}

void LightPrePass::calc() {
    mBufferIndex = (mBufferIndex == 0) ? 1 : 0;

    agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
        mUserLightMgrs.getBufferPtr();
    const u32 num = static_cast<u32>(mUserLightMgrs.size());
    for (u32 i = 0; i != num; ++i) {
        if (light_mgrs[i])
            light_mgrs[i]->calc();
    }

    if ((~mLightBufferState & 3) == 0)
        mLightBufferState &= ~static_cast<u32>(3);
}

// NON_MATCHING: the view-projection product and the terms of the projection are computed and
// scheduled in a different order with a different register allocation; the values are the same.
void LightPrePass::calcContext_(s32 view_index) {
    Context& context = getContext(view_index);

    const f32 near = context.mViewFrustum.mNearDistance;
    const f32 far = context.mViewFrustum.mFarDistance;

    context.mState &=
        ~(Context::State_BufferCreated | Context::State_ReleasePending | Context::State_InUse);
    context.mLastViewMatrix = context.mViewFrustum.mViewMatrix;
    context.mViewProjMatrix.setMul(context.mViewFrustum.mProjectionMatrix,
                                   context.mViewFrustum.mViewMatrix);
    context.mDepthScale = 1.0f - near / far;
    context.mDepthLength = far - near;
    context.mInvDepthLength = 1.0f / (far - near);
    context.mFovyAspect = context.mViewFrustum.mAspect * context.mViewFrustum.mTanHalfFovy;
    context.mDepthSign = -1.0f;
    context.mProjOffsetX = context.mViewFrustum.mOffset.x * 2.0f * context.mFovyAspect;
    context.mProjOffsetY =
        context.mViewFrustum.mOffset.y * 2.0f * context.mViewFrustum.mTanHalfFovy;

    const u8 buffer_index = static_cast<u8>(mBufferIndex);
    context.mUniformBlock.mViewIndex = buffer_index;
    const agl::GPUMemAddrBase addr(context.mUniformBlock.mMemAddr,
                                   buffer_index * context.mUniformBlock.mViewStride *
                                       context.mUniformBlock.mStride);
    context.mUniformBlock.mGpuAddr = addr.getAlignmentAddress();

    s32 num = mPointLightMgr->calcView(view_index, context, mBufferIndex);
    num += mSpotLightMgr->calcView(view_index, context, mBufferIndex);
    num += mProjLightMgr->calcView(view_index, context, mBufferIndex);

    agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
        mUserLightMgrs.getBufferPtr();
    const u32 mgr_num = static_cast<u32>(mUserLightMgrs.size());
    for (u32 i = 0; i != mgr_num; ++i) {
        if (light_mgrs[i])
            num += light_mgrs[i]->calcView(view_index, context, mBufferIndex);
    }

    if (num == 0)
        context.mDrawFlags |= 1;
    else
        context.mDrawFlags &= ~static_cast<u32>(1);
}

void LightPrePass::calcContext(s32 view_index, const sead::Matrix34f& view,
                               const sead::Matrix44f& proj, f32 near, f32 far, f32 fovy, f32 aspect,
                               const sead::Vector2f& offset) {
    getContext(view_index).mViewFrustum.update(view, proj, near, far, fovy, aspect, offset);
    calcContext_(view_index);
}

// NON_MATCHING: the half float packing is expressed with a different combination of masks and
// shifts, the loop uses a different induction form and the texture setup stores are ordered
// differently; the values written are the same.
void LightPrePass::updateSpecPowTex_() {
    u8* const base = mSpecularPowerTexMem.getAlignmentAddress();
    const u32 width = mSpecularPowerTexWidth;
    if (width != 0) {
        u16* cursor = reinterpret_cast<u16*>(base);
        for (u32 i = 0; i != width; ++i) {
            const f32 t = static_cast<f32>(i) / static_cast<f32>(width);
            const f32 power =
                evaluateCurve(mSpecularPowerCurve.getCurve(0), t) * mSpecularPowerCurveParam0.x +
                mSpecularPowerCurveParam0.y;
            const f32 intensity =
                evaluateCurve(mSpecularPowerCurve.getCurve(1), t) * mSpecularPowerCurveParam1.x +
                mSpecularPowerCurveParam1.y;
            *cursor++ = detail::toHalfFloat(power);
            *cursor++ = detail::toHalfFloat(intensity);
        }
    }

    mSpecularPowerTextureData.initialize_(
        agl::TextureType::cTextureType_2D, agl::TextureFormat::cTextureFormat_R16_G16_float,
        mSpecularPowerTexWidth, 1, 1, 1, agl::TextureAttribute(0), agl::MultiSampleType(0), true);
    mSpecularPowerTextureData.setDebugLabel("agl::lght::LightPrePass");
    mSpecularPowerTextureData.setImagePtr(mSpecularPowerTexMem.getVoidAddr(), 0);
    agl::TextureDataInitializerRAW::copyTileImage(&mSpecularPowerTextureData,
                                                  mSpecularPowerTexMem.getVoidAddr(), 0);
    mSpecularPowerSampler.applyTextureData(mSpecularPowerTextureData);

    mSpecularPowerSampler.mSamplerObject.mMagFilter = 0;
    mSpecularPowerSampler.mSamplerObject.mMinFilter = 0;
    mSpecularPowerSampler.mSamplerObject.mMipFilter = 0;
    mSpecularPowerSampler.mSamplerObject.mWrapModeS =
        static_cast<u8>(NVN_WRAP_MODE_MIRRORED_REPEAT);
    mSpecularPowerSampler.mSamplerObject.mWrapModeT =
        static_cast<u8>(NVN_WRAP_MODE_MIRRORED_REPEAT);
    mSpecularPowerSampler.mSamplerObject.mWrapModeR =
        static_cast<u8>(NVN_WRAP_MODE_MIRRORED_REPEAT);
    mSpecularPowerSampler.setDirtyFlag(2);
    mSpecularPowerSampler.setDirtyFlag(4);
}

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
