#include "effect/aglFxVolumeMask.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::utl {

// The canonical instantiations live in aglParameter.cpp, where ParameterBase's accessors are
// visible and get inlined into the generated virtual functions (clone in particular). Suppress
// duplicate instantiations here so the linker does not pick this translation unit's version.
extern template class Parameter<bool>;
extern template class Parameter<f32>;
extern template class Parameter<s32>;
extern template class Parameter<sead::Color4f>;

}  // namespace agl::utl

namespace agl::fx {

namespace {

// The shader program the debug view of the layers is drawn with.
constexpr s32 cVolumeMaskDebugProgramIndex = 187;
// The shader program that reduces the depth and the shadow maps of the view.
constexpr s32 cVolumeMaskReduceProgramIndex = 183;
// The shader program that builds the mask of a layer from its depth slice.
constexpr s32 cVolumeMaskLayerProgramIndex = 184;
// The shader program that ray marches a layer's depth slice.
constexpr s32 cVolumeMaskRayMarchProgramIndex = 185;

// The distance drawDebug adds to a layer so its depth stays clear of the near plane.
constexpr f32 cDebugLayerDepthBias = 7.6293945e-06f;

/// Biases a clip space position into the [0, 1] texture space of a mask without flipping the y
/// axis, the way the ray march addresses the layers.
const sead::Matrix44f cClipToMaskUvMatrix(0.5f, 0.0f, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f,
                                          0.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f);

/// Draws the two triangles covering the unit quad, the shape the reductions and the layers render
/// with.
void drawQuadTriangle(DrawContext* draw_context) {
    const IndexStream& index_stream = utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
        utl::PrimitiveShape::DrawType::Solid);
    if (index_stream.getNumIndices() == 0)
        return;

    nvnCommandBufferDrawElements(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        index_stream.getDrawPrimitive(), static_cast<NVNindexType>(index_stream.getFormat()),
        index_stream.getNumIndices(), nvnBufferGetAddress(index_stream.getBufferObj()));
}

}  // namespace

// NON_MATCHING: the default color is materialized with immediate moves rather than being loaded
// from read-only constants; the same color is written.
VolumeMask::UnitParameter::UnitParameter() {
    mRenderMaskColor = sead::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
}

// NON_MATCHING: codegen only. The parameter members are zero-initialized before their constructors
// with one store per field where the original merges the whole block into a single zero-fill; the
// base, member and body initialization are otherwise the same.
VolumeMask::VolumeMask() : utl::IParameterIO("aglvolm", 0) {
    mFormat = static_cast<u32>(TextureFormat::cTextureFormat_R16_float);
    _24c = 0;
    mIsUseRayMarch = 0;
    mIsDebug = 0;
    mIsDebugHighlightLayer = 1;
    _256 = 0;

    addList(&mParameterList, "volume_mask");
    detail::RootNode::setNodeMeta(this, "Icon=CIRCLE_BLACK");
}

// NON_MATCHING: codegen only. The same buffers are released and the same members destroyed in the
// same order; only the register allocation and the scheduling of the element destructor loop
// differ.
VolumeMask::~VolumeMask() {
    mUnitParameters.freeBuffer();
    mUnits.freeBuffer();

    for (s32 i = 0; i < mViews.size(); ++i) {
        View& view = mViews[i];
        view.mMaskSamplers.freeBuffer();
        view.mMaskTextures.freeBuffer();
        view.mLayerSamplers.freeBuffer();
        view.mLayerTextures.freeBuffer();
    }
    mViews.freeBuffer();

    mDebugTexturePage.cleanUp();
}

void VolumeMask::reflectCommonConfig() {
    mShadowmapReduceLevelParam = mCommonConfig.mShadowmapReduceLevel;
    mIsDepthConvolveMaxParam = mCommonConfig.mIsDepthConvolveMax;
    mIsShadowConvolveMaxParam = mCommonConfig.mIsShadowConvolveMax;
}

void VolumeMask::reflectUnitConfig(u32 unit) {
    const Unit& u = mUnits[unit];
    UnitParameter& param = mUnitParameters[unit];

    param.mEnable = u.mEnable;
    param.mAutoAdjustNear = u.mAutoAdjustNear;
    param.mLayerReduceLevel = u.mLayerReduceLevel;
    param.mLayerNumber = u.mLayerNumber;
    param.mLayerDistNonlinear = u.mLayerDistNonlinear;
    param.mShadowmapAmpLow = u.mShadowmapAmpLow;
    param.mShadowmapAmpHigh = u.mShadowmapAmpHigh;
    param.mShadowmapPcfType = u.mShadowmapPcfType;
    param.mRangeNear = u.mRangeNear;
    param.mRangeFar = u.mRangeFar;
    param.mGaussianKernel = u.mGaussianKernel;
    param.mRenderMaskColor = u.mRenderMaskColor;
}

// NON_MATCHING: codegen only. The shadow state is zeroed with four copies of
// sead::Matrix44f::zero where the original merges the whole state into one zeroing block, and the
// inlined sead::Buffer element construction and the block ordering are scheduled differently; the
// same buffers, parameters and default values are set.
void VolumeMask::initialize(const InitializeArg& arg, sead::Heap* heap) {
    mViews.tryAllocBuffer(arg.mNumViews, heap, 8);

    mUnitParameters.tryAllocBuffer(arg.mNumLayers, heap, 8);
    mUnits.tryAllocBuffer(arg.mNumLayers, heap, 8);

    for (s32 i = 0; i < mViews.size(); ++i) {
        View& view = mViews[i];
        view.mMaskSamplers.tryAllocBuffer(arg.mNumLayers, heap, 8);
        view.mMaskTextures.tryAllocBuffer(arg.mNumLayers, heap, 8);
        view.mLayerSamplers.tryAllocBuffer(arg.mNumLayers, heap, 8);
        view.mLayerTextures.tryAllocBuffer(arg.mNumLayers, heap, 8);

        for (s32 j = 0; j < arg.mNumLayers; ++j) {
            view.mMaskTextures[j] = nullptr;
            view.mLayerTextures[j] = nullptr;
        }
    }

    mEnable.init(true, "enable", "有効", &mCommonParamObj);
    mShadowmapReduceLevelParam.init(2, "shadowmap_reduce_level",
                                    "参照時のシャドウマップの幅（元画像に対する分割数）",
                                    "Min = 0, Max = 8, Mode = MinMaxLock", &mCommonParamObj);
    mIsDepthConvolveMaxParam.init(false, "depth_convolve_max", "Max を使って縮小デプスを作成する",
                                  &mCommonParamObj);
    mIsShadowConvolveMaxParam.init(true, "shadow_convolve_max",
                                   "Max を使って縮小シャドウマップを作成する", &mCommonParamObj);
    mParameterList.addObj(&mCommonParamObj, "common");

    for (s32 i = 0; i < mUnitParameters.size(); ++i) {
        UnitParameter& unit = mUnitParameters[i];
        unit.mEnable.init(true, "enable", "有効", &unit);
        unit.mAutoAdjustNear.init(false, "autoAdjustNear", "Near 平面をカメラから取得する", &unit);
        unit.mLayerReduceLevel.init(3, "layer_reduce_level", "レイヤーの幅（元画像に対する分割数）",
                                    "Min = 0, Max = 8, Mode = MinMaxLock", &unit);
        unit.mLayerNumber.init(0x100, "layer_number", "レイヤーの枚数", "Min = 0, Max =  256",
                               &unit);
        unit.mLayerDistNonlinear.init(1.0f, "layer_dist_nonlinear", "レイヤーの距離にかかる乗数",
                                      "Min = 0, Max = 4", &unit);
        unit.mShadowmapAmpLow.init(-1.0f, "shadowmap_amp_low", "マッピング範囲（暗）",
                                   "Min = -8, Max = 8", &unit);
        unit.mShadowmapAmpHigh.init(1.0f, "shadowmap_amp_high", "マッピング範囲（明）",
                                    "Min = -8, Max = 8", &unit);
        unit.mShadowmapPcfType.init(0, "shadowmap_pcf_type", "シャドウマップ参照時の PCF 処理",
                                    &unit);
        unit.mRangeNear.init(1.0f, "range_near", "範囲（近）", "Min = 0, Max = 100", &unit);
        unit.mRangeFar.init(25.0f, "range_far", "範囲（遠）", "Min = 1, Max = 10000", &unit);
        unit.mGaussianKernel.init(3, "gaussian_kernel", "ガウシアンのカーネルサイズ", &unit);
        unit.mRenderMaskColor.init(sead::Color4f(1.0f, 0.788f, 0.46f, 1.0f), "render_mask_color",
                                   "マスク画像レンダリング時の色", &unit);

        sead::FormatFixedSafeString<32> name("unit_%d", i);
        mParameterList.addObj(&unit, name);
    }

    mCommonConfig.mShadowmapReduceLevel = mShadowmapReduceLevelParam.ref();
    mCommonConfig.mIsDepthConvolveMax = mIsDepthConvolveMaxParam.ref();
    mCommonConfig.mIsShadowConvolveMax = mIsShadowConvolveMaxParam.ref();

    for (s32 i = 0; i < mUnitParameters.size(); ++i) {
        UnitParameter& param = mUnitParameters[i];
        Unit& unit = mUnits[i];

        unit.mEnable = param.mEnable.ref();
        unit.mAutoAdjustNear = param.mAutoAdjustNear.ref();
        unit.mLayerReduceLevel =
            static_cast<u8>(sead::Mathi::min(param.mLayerReduceLevel.ref(), 5));
        unit.mLayerNumber = static_cast<u16>(param.mLayerNumber.ref());
        unit.mLayerDistNonlinear = param.mLayerDistNonlinear.ref();
        unit.mShadowmapAmpLow = param.mShadowmapAmpLow.ref();
        unit.mShadowmapAmpHigh = param.mShadowmapAmpHigh.ref();
        unit.mShadowmapPcfType = static_cast<u8>(param.mShadowmapPcfType.ref());
        unit.mRangeNear = param.mRangeNear.ref();
        unit.mRangeFar = param.mRangeFar.ref();
        unit.mGaussianKernel = static_cast<u8>(param.mGaussianKernel.ref());
        unit.mRenderMaskColor = param.mRenderMaskColor.ref();

        if (sead::Mathf::abs(unit.mLayerDistNonlinear - 1.0f) < 0.01f)
            unit.mLayerDistNonlinear = 1.0f;
    }

    mDebugTexturePage.setUp(arg.mNumViews, sead::SafeString("VolumeMask"), heap);
}

void VolumeMask::setRenderInfo(u32 view_index, u32 width, u32 height) {
    View& view = mViews[view_index];
    view.mWidth = static_cast<s32>(width);
    view.mHeight = static_cast<s32>(height);
}

void VolumeMask::setShadowMap(u32 view_index, u32 num, const TextureSampler& sampler,
                              const sead::Matrix44f* projections, const f32* amps) {
    View& view = mViews[view_index];
    view.mShadowNum = static_cast<s32>(num);
    view.mShadowSampler = &sampler;

    if (num == 0) {
        // The ray march always reads the first slot, so it gets the first projection and no
        // shadow contribution.
        view.mShadowProjections[0] = projections[0];
        view.mShadowAmp[0] = 0.0f;
        return;
    }

    for (u32 i = 0; i < static_cast<u32>(view.mShadowNum); ++i) {
        const s32 slot = static_cast<s32>(i);
        view.mShadowProjections[slot] = projections[i];
        view.mShadowAmp[slot] = amps[i];
    }
    // The slots without a shadow map do not contribute to the shadow.
    for (s32 i = view.mShadowNum; i < View::cShadowNum; ++i)
        view.mShadowAmp[i] = 0.0f;
}

void VolumeMask::setViewInfo(u32 view_index, const sead::Matrix44f& projection,
                             const sead::Matrix34f& view_mtx, f32 near, f32 far) {
    View& view = mViews[view_index];
    view.mProjection = projection;
    view.mView = view_mtx;
    view.mNear = near;
    view.mFar = far;

    // The depth the ray march reconstructs is scaled by the projection's x and y terms and by
    // the w row of the projection matrix.
    const f32 projection_scale = 1.0f / sead::Mathf::abs(view.mProjection.m[3][2]);
    view.mDepthScaleX = 1.0f / (projection_scale * view.mProjection.m[0][0] / near * near);
    view.mDepthScaleY = 1.0f / (projection_scale * view.mProjection.m[1][1] / near * near);

    view.mInvView.setInverse(view.mView);
}

void VolumeMask::allocateMaskTexture(DrawContext* draw_context, u32 view_index) {
    View& view = mViews[view_index];
    if (!view.mIsEnable)
        return;

    for (s32 i = 0; i < mUnits.size(); ++i) {
        const u8 reduce_level = mUnits[i].mLayerReduceLevel;
        const u32 width = sead::Mathu::max(static_cast<u32>(view.mWidth) >> reduce_level, 1u);
        const u32 height = sead::Mathu::max(static_cast<u32>(view.mHeight) >> reduce_level, 1u);

        view.mMaskTextures[i] = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("volume mask - mask"),
            static_cast<TextureFormat>(mFormat), width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        view.mMaskSamplers[i].applyTextureData(*view.mMaskTextures[i]);
    }
}

void VolumeMask::releaseMaskTexture(u32 view_index) {
    View& view = mViews[view_index];
    if (!view.mIsEnable)
        return;

    for (s32 i = 0; i < mUnits.size(); ++i) {
        if (view.mMaskTextures[i] == nullptr)
            continue;

        utl::DynamicTextureAllocator::instance()->free(view.mMaskTextures[i]);
        view.mMaskTextures[i] = nullptr;
    }
}

// NON_MATCHING: codegen only. The layer, depth and shadow textures are allocated in the same order
// with the same arguments and the same samplers are bound; the compiler reuses the computed mip
// texture address instead of recomputing it and unrolls the clearing loop differently.
void VolumeMask::allocateTempTexture(DrawContext* draw_context, u32 view_index) const {
    View& view = mViews[view_index];

    // The layer textures are re-allocated every frame, so drop the ones of the previous frame
    // first. The reduced depth textures are kept per reduction level and only allocated once.
    for (s32 i = 0; i < view.mLayerTextures.size(); ++i)
        view.mLayerTextures[i] = nullptr;

    for (s32 i = 0; i < 6; ++i) {
        view.mMipTextures[i] = nullptr;
        view.mMipAddresses[i] = GPUMemAddrBase();
    }

    for (s32 i = 0; i < mUnits.size(); ++i) {
        const Unit& unit = mUnits[i];
        const s32 reduce_level = unit.mLayerReduceLevel;
        const u32 width = sead::Mathu::max(static_cast<u32>(view.mWidth) >> reduce_level, 1u);
        const u32 height = sead::Mathu::max(static_cast<u32>(view.mHeight) >> reduce_level, 1u);

        view.mLayerTextures[i] = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("volume mask - layer"),
            static_cast<TextureFormat>(mFormat), width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        view.mLayerSamplers[i].applyTextureData(*view.mLayerTextures[i]);

        if (view.mMipTextures[reduce_level] != nullptr)
            continue;

        if (mIsUseRayMarch != 0) {
            view.mMipTextures[reduce_level] = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, sead::SafeString("volume mask - depth"),
                TextureFormat::cTextureFormat_Depth_32, width, height, 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
            view.mMipAddresses[reduce_level].invalidate();
        } else {
            view.mMipTextures[reduce_level] = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, sead::SafeString("volume mask - depth"),
                TextureFormat::cTextureFormat_Depth_32, width, height, 1,
                reinterpret_cast<GPUMemVoidAddr*>(&view.mMipAddresses[reduce_level]),
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        }
    }

    // The reduced shadow map the ray march samples is not needed if the shadow map is used at its
    // full resolution.
    if (mCommonConfig.mShadowmapReduceLevel == 0)
        return;

    const TextureData& shadow_texture = view.mShadowSampler->getTextureData();
    const u32 shadow_width =
        sead::Mathi::max(shadow_texture.getWidth() >> mCommonConfig.mShadowmapReduceLevel, 1);
    const u32 shadow_height =
        sead::Mathi::max(shadow_texture.getMinHeight_(),
                         shadow_texture.getHeight() >> mCommonConfig.mShadowmapReduceLevel);

    if (view.mShadowNum == 0) {
        view.mTempTexture = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("volume mask - shadow"),
            TextureFormat::cTextureFormat_Depth_32, shadow_width, shadow_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    } else {
        view.mTempTexture = utl::DynamicTextureAllocator::instance()->allocArray(
            draw_context, sead::SafeString("volume mask - shadow"),
            TextureFormat::cTextureFormat_Depth_32, shadow_width, shadow_height,
            static_cast<u32>(view.mShadowNum), 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    }

    view.mTempSampler.applyTextureData(*view.mTempTexture);
    view.mTempSampler.markCompareDirty();
    view.mTempSampler.setDirtyFlag(0x10);
    view.mTempSampler.mSamplerObject.mCompareFunc =
        view.mShadowSampler->mSamplerObject.mCompareFunc;
    view.mTempSampler.markCompareDirty();
    view.mTempSampler.setDirtyFlag(0x10);
}

// NON_MATCHING: codegen only. The same textures are released in the same order; only the register
// allocation and the instruction order of the loop differ.
void VolumeMask::releaseTempTexture(u32 view_index) const {
    View& view = mViews[view_index];

    for (s32 i = 0; i < mUnits.size(); ++i) {
        if (view.mLayerTextures[i] != nullptr) {
            utl::DynamicTextureAllocator::instance()->free(view.mLayerTextures[i]);
            view.mLayerTextures[i] = nullptr;
        }

        const s32 reduce_level = mUnits[i].mLayerReduceLevel;
        if (view.mMipTextures[reduce_level] != nullptr) {
            utl::DynamicTextureAllocator::instance()->free(view.mMipTextures[reduce_level]);
            view.mMipTextures[reduce_level] = nullptr;
            view.mMipAddresses[reduce_level].invalidate();
        }
    }

    if (view.mTempTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(view.mTempTexture);
        view.mTempTexture = nullptr;
    }
}

// NON_MATCHING: codegen only. The same render targets are applied, the same depth address, array
// slice, virtual size and physical area are set and the same viewport is applied; the compiler
// proves the physical area minimum from the positive texture size and keeps fewer temporaries.
void VolumeMask::bindRenderBuffer(DrawContext* draw_context, u32 view_index,
                                  TextureData* layer_texture, TextureData* depth_texture,
                                  GPUMemVoidAddr depth_address, u32 array_slice,
                                  bool apply_viewport) const {
    View& view = mViews[view_index];
    view.mRenderBuffer.setRenderTargetColorNullAll();
    view.mRenderBuffer.setRenderTargetDepth(nullptr);

    u32 width = 0;
    u32 height = 0;

    if (layer_texture != nullptr) {
        width = sead::Mathu::max(static_cast<u32>(layer_texture->getWidth()), 1u);
        height = sead::Mathi::max(layer_texture->getMinHeight_(), layer_texture->getHeight());

        view.mRenderTargetColor.applyTextureData(*layer_texture);
        view.mRenderBuffer.setRenderTargetColor(0, &view.mRenderTargetColor);
    }

    if (depth_texture != nullptr) {
        width = sead::Mathu::max(static_cast<u32>(depth_texture->getWidth()), 1u);
        height = sead::Mathi::max(depth_texture->getMinHeight_(), depth_texture->getHeight());

        view.mRenderTargetDepth.applyTextureData(*depth_texture);
        view.mRenderTargetDepth.setHiZBuffer(depth_address);
        view.mRenderTargetDepth.setArraySlice(array_slice);
        view.mRenderBuffer.setRenderTargetDepth(&view.mRenderTargetDepth);
    }

    view.mRenderBuffer.setVirtualSize(
        sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));
    view.mRenderBuffer.setPhysicalArea(
        sead::BoundBox2f(0.0f, 0.0f, static_cast<f32>(width), static_cast<f32>(height)));
    view.mRenderBuffer.bind(draw_context);

    if (apply_viewport) {
        sead::Viewport viewport(view.mRenderBuffer);
        viewport.apply(draw_context, view.mRenderBuffer);
    }
}

// NON_MATCHING: codegen only. The same program variation, render state, sampler state, uniforms and
// draw calls are set up in the same order with the same values; the height of the scene depth that
// the search for the reduction level compares against is clamped before the first comparison
// instead of inside it, and the temporary textures and the sampler state live in different stack
// slots.
void VolumeMask::drawReduceDepth(DrawContext* draw_context, u32 view_index,
                                 const TextureSampler& depth_sampler) const {
    View& view = mViews[view_index];

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cVolumeMaskReduceProgramIndex);
    // The first macro selects whether the reduction keeps the maximum of the depth values it
    // reads.
    program = program->getVariation(program->getVariationMacros()[0].mVariationNum *
                                    mCommonConfig.mIsDepthConvolveMax);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(true);
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
    graphics_context.setBlendEnable(0, false);
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));
    graphics_context.apply(draw_context);

    program->activate(draw_context, true);
    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    const TextureData& depth_texture = depth_sampler.getTextureData();
    const u32 depth_width = sead::Mathu::max(static_cast<u32>(depth_texture.getWidth()), 1u);
    const u32 depth_height =
        sead::Mathi::max(depth_texture.getMinHeight_(), depth_texture.getHeight());

    // The depth of the scene can be smaller than the mask, so the reduction starts at the level
    // the depth texture is at.
    const u32 mask_width = static_cast<u32>(view.mWidth);
    const u32 mask_height = static_cast<u32>(view.mHeight);
    s32 reduce_level = 0;
    while (reduce_level < 6 && mask_width >= (depth_width << (reduce_level + 1)) &&
           mask_height >= (depth_height << (reduce_level + 1)))
        ++reduce_level;

    // The reductions stop at the highest level that has a texture to be rendered into.
    s32 num_mip = 0;
    for (s32 i = 0; i < 6; ++i) {
        if (view.mMipTextures[i] != nullptr)
            num_mip = i + 1;
    }

    // The reduction reads the depth with bilinear filtering and no mip level of its own.
    view.mDepthSampler.mSamplerObject.mMagFilter = 0;
    view.mDepthSampler.mSamplerObject.mMinFilter = 0;
    view.mDepthSampler.mSamplerObject.mMipFilter = 1;
    view.mDepthSampler.setDirtyFlag(4);

    // Level 0 has the size of the mask, so the depth of the scene is drawn into it without being
    // reduced first.
    if (reduce_level != 0 && view.mMipTextures[0] != nullptr) {
        const u32 width = sead::Mathu::max(static_cast<u32>(depth_texture.getWidth()), 1u);
        const u32 height =
            sead::Mathi::max(depth_texture.getMinHeight_(), depth_texture.getHeight());

        view.mDepthSampler.applyTextureData(depth_texture);

        const sead::Vector2f inv_size(1.0f / static_cast<f32>(width),
                                      1.0f / static_cast<f32>(height));
        UniformLocation* uniform = program->getUniform(9);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &inv_size);

        view.mDepthSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        bindRenderBuffer(draw_context, view_index, nullptr, view.mMipTextures[0],
                         view.mMipAddresses[0].getVoidAddr(), 0, true);
        drawQuadTriangle(draw_context);
        view.mRenderTargetDepth.invalidateGPUCache(draw_context);
    }

    // Every further level halves the one above it. A level without a texture of its own is
    // rendered into a temporary one that is freed once the level below it has been drawn.
    const TextureData* src_texture = &depth_texture;
    bool is_src_temp = false;
    for (s32 i = reduce_level + 1; i < num_mip; ++i) {
        const u32 src_width = sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
        const u32 src_height =
            sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight());

        TextureData* mip_texture = view.mMipTextures[i];
        TextureData* dst_texture = mip_texture;
        if (dst_texture == nullptr) {
            dst_texture = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, sead::SafeString("volume mask - temp depth"),
                TextureFormat::cTextureFormat_Depth_32, sead::Mathu::max(src_width >> 1, 1u),
                sead::Mathu::max(src_height >> 1, 1u), 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        }

        view.mDepthSampler.applyTextureData(*src_texture);

        const sead::Vector2f inv_size(1.0f / static_cast<f32>(src_width),
                                      1.0f / static_cast<f32>(src_height));
        UniformLocation* uniform = program->getUniform(9);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &inv_size);

        view.mDepthSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        // A level that was allocated by the layer keeps its GPU memory address as its HiZ buffer.
        GPUMemVoidAddr depth_address = GPUMemVoidAddr();
        if (mip_texture != nullptr)
            depth_address = view.mMipAddresses[i].getVoidAddr();

        bindRenderBuffer(draw_context, view_index, nullptr, dst_texture, depth_address, 0, true);
        drawQuadTriangle(draw_context);

        if (is_src_temp)
            utl::DynamicTextureAllocator::instance()->free(src_texture);
        view.mRenderTargetDepth.invalidateGPUCache(draw_context);

        src_texture = dst_texture;
        is_src_temp = mip_texture == nullptr;
    }

    if (is_src_temp)
        utl::DynamicTextureAllocator::instance()->free(src_texture);
}

// NON_MATCHING: codegen only. The same program variation, render state, sampler state, uniforms and
// draw calls are set up in the same order with the same values; the two size comparisons that guard
// a halving step of the shadow map are combined into a single comparison where the original
// branches out of each of them, and the sizes of the textures read and written use different
// registers and stack slots.
void VolumeMask::drawReduceShadow(DrawContext* draw_context, u32 view_index) const {
    if (mCommonConfig.mShadowmapReduceLevel == 0)
        return;

    View& view = mViews[view_index];

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cVolumeMaskReduceProgramIndex);
    // The first macro selects whether the reduction keeps the maximum of the shadow values it
    // reads, the second one whether the shadow maps are an array texture.
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
        program->getVariationMacros();
    const u32 convolve_variation = macros[0].mVariationNum * mCommonConfig.mIsShadowConvolveMax;
    const u32 shadow_array_variation = macros[1].mVariationNum;
    program = program->getVariation(convolve_variation +
                                    (view.mShadowNum != 0 ? shadow_array_variation : 0));

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(true);
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
    graphics_context.setBlendEnable(0, false);
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));
    graphics_context.apply(draw_context);

    program->activate(draw_context, true);
    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    // The reduction reads the shadow maps with bilinear filtering and no mip level of its own.
    view.mDepthSampler.mSamplerObject.mMagFilter = 0;
    view.mDepthSampler.mSamplerObject.mMinFilter = 0;
    view.mDepthSampler.mSamplerObject.mMipFilter = 1;
    view.mDepthSampler.setDirtyFlag(4);

    const TextureData* reduced_texture = view.mTempTexture;
    const u32 reduced_width = sead::Mathu::max(static_cast<u32>(reduced_texture->getWidth()), 1u);
    const u32 reduced_height =
        sead::Mathi::max(reduced_texture->getMinHeight_(), reduced_texture->getHeight());

    const TextureData& shadow_texture = view.mShadowSampler->getTextureData();
    const u32 shadow_width = sead::Mathu::max(static_cast<u32>(shadow_texture.getWidth()), 1u);
    const u32 shadow_height =
        sead::Mathi::max(shadow_texture.getMinHeight_(), shadow_texture.getHeight());

    // A step of the reduction reads a texture of at most twice the size of the one it writes, so
    // the shadow map is halved until it is down to that size. A step without a texture to write
    // into renders into a temporary one that is freed once the step below it has been drawn.
    const TextureData* src_texture = &shadow_texture;
    u32 src_width = shadow_width;
    u32 src_height = shadow_height;
    bool is_src_temp = false;
    while (src_width > reduced_width * 2 && src_height > reduced_height * 2) {
        TextureData* dst_texture;
        if (view.mShadowNum == 0) {
            dst_texture = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, sead::SafeString("volume mask - temp shadow"),
                TextureFormat::cTextureFormat_Depth_32, src_width >> 1, src_height >> 1, 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        } else {
            dst_texture = utl::DynamicTextureAllocator::instance()->allocArray(
                draw_context, sead::SafeString("volume mask - temp shadow"),
                TextureFormat::cTextureFormat_Depth_32, src_width >> 1, src_height >> 1,
                static_cast<u32>(view.mShadowNum), 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        }

        view.mDepthSampler.applyTextureData(*src_texture);

        const sead::Vector2f inv_size(1.0f / static_cast<f32>(src_width),
                                      1.0f / static_cast<f32>(src_height));
        UniformLocation* uniform = program->getUniform(9);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 2, &inv_size);

        view.mDepthSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        for (u32 i = 0; i < static_cast<u32>(view.mShadowNum); ++i) {
            bindRenderBuffer(draw_context, view_index, nullptr, dst_texture, GPUMemVoidAddr(), i,
                             i == 0);

            const f32 slice = static_cast<f32>(i);
            uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &slice);

            drawQuadTriangle(draw_context);
        }

        if (is_src_temp)
            utl::DynamicTextureAllocator::instance()->free(src_texture);
        view.mRenderTargetDepth.invalidateGPUCache(draw_context);

        src_texture = dst_texture;
        src_width = sead::Mathu::max(static_cast<u32>(dst_texture->getWidth()), 1u);
        src_height = sead::Mathi::max(dst_texture->getMinHeight_(), dst_texture->getHeight());
        is_src_temp = true;
    }

    // The last step writes the reduced shadow map the ray march samples.
    const u32 width = sead::Mathu::max(static_cast<u32>(src_texture->getWidth()), 1u);
    const u32 height = sead::Mathi::max(src_texture->getMinHeight_(), src_texture->getHeight());

    view.mDepthSampler.applyTextureData(*src_texture);

    const sead::Vector2f inv_size(1.0f / static_cast<f32>(width), 1.0f / static_cast<f32>(height));
    UniformLocation* uniform = program->getUniform(9);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &inv_size);

    view.mDepthSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    for (u32 i = 0; i < static_cast<u32>(view.mShadowNum); ++i) {
        bindRenderBuffer(draw_context, view_index, nullptr, view.mTempTexture, GPUMemVoidAddr(), i,
                         i == 0);

        const f32 slice = static_cast<f32>(i);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &slice);

        drawQuadTriangle(draw_context);
    }

    view.mRenderTargetDepth.invalidateGPUCache(draw_context);

    if (is_src_temp)
        utl::DynamicTextureAllocator::instance()->free(src_texture);
}

// NON_MATCHING: codegen only. The same program variation, render state, sampler state, uniforms and
// draw calls are set up in the same order with the same values; the mask clear and the graphics
// state reuse different stack slots and the size of the projection uniform of a view without shadow
// maps is selected inline instead of branching around it.
void VolumeMask::drawLayer(DrawContext* draw_context, u32 view_index, u32 unit_index) const {
    const View& view = mViews[view_index];
    const Unit& unit = mUnits[unit_index];

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cVolumeMaskLayerProgramIndex);
    // The first macro selects the variation for the number of shadow maps the view samples, the
    // second one the shadow map filtering the layer reads it with.
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
        program->getVariationMacros();
    program = program->getVariation(macros[0].mVariationNum * view.mShadowNum +
                                    unit.mShadowmapPcfType * macros[1].mVariationNum);

    // The layer is drawn into its mask and reads the reduced depth of its reduction level.
    const u8 reduce_level = unit.mLayerReduceLevel;
    bindRenderBuffer(draw_context, view_index, view.mMaskTextures[unit_index],
                     view.mMipTextures[reduce_level],
                     view.mMipAddresses[reduce_level].getVoidAddr(), 0, true);

    {
        sead::Viewport viewport(view.mRenderBuffer);
        view.mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor,
                                     sead::Color4f::cBlack, 1.0f, 0, viewport, true);
    }

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_LESS));
    graphics_context.setBlendEnable(0, true);
    graphics_context.setBlendFactor(
        0, static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_ALPHA),
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE));
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));
    graphics_context.apply(draw_context);

    // The layer reads the reduced shadow map the ray march builds, unless the shadow map is used
    // at its full resolution.
    const TextureSampler* shadow_sampler =
        mCommonConfig.mShadowmapReduceLevel == 0 ? view.mShadowSampler : &view.mTempSampler;

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(10);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 16, &view.mProjection);

    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 12, &view.mInvView);

    const f32 layer_step = 1.0f / static_cast<f32>(unit.mLayerNumber - 1);
    const sead::Vector4f depth_range(layer_step, view.mNear, view.mFar,
                                     1.0f - view.mNear / view.mFar);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &depth_range);

    const s32 layer_num = unit.mLayerNumber;
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &layer_num);

    const TextureData& shadow_texture = shadow_sampler->getTextureData();
    const u32 shadow_width = sead::Mathu::max(static_cast<u32>(shadow_texture.getWidth()), 1u);
    const u32 shadow_height =
        sead::Mathi::max(shadow_texture.getMinHeight_(), shadow_texture.getHeight());
    const sead::Vector2f inv_shadow_size(1.0f / static_cast<f32>(shadow_width),
                                         1.0f / static_cast<f32>(shadow_height));
    uniform = program->getUniform(9);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &inv_shadow_size);

    const sead::Vector2f shadow_amp(unit.mShadowmapAmpHigh - unit.mShadowmapAmpLow,
                                    unit.mShadowmapAmpLow);
    uniform = program->getUniform(8);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &shadow_amp);

    const s32 shadow_num = view.mShadowNum;

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, shadow_num ? shadow_num * 16 : 16,
                               view.mShadowProjections);

    uniform = program->getUniform(7);
    if (uniform->isValid()) {
        sead::Vector4f shadow_amps[View::cShadowNum];
        for (s32 i = 0; i < shadow_num; ++i) {
            shadow_amps[i].x = view.mShadowAmp[i];
            shadow_amps[i].y = 0.0f;
            shadow_amps[i].z = 0.0f;
            shadow_amps[i].w = 0.0f;
        }
        uniform->setUniformNVN(draw_context, shadow_num == 1 ? 1 : shadow_num * 4, shadow_amps);
    }

    shadow_sampler->activate(draw_context, program->getSamplerLocation(1), -1, false);

    const f32 range_near = unit.mAutoAdjustNear && view.mNear > 0.0f ? view.mNear : unit.mRangeNear;
    const f32 range_span =
        sead::Mathf::max(unit.mRangeFar - range_near, (unit.mRangeFar - unit.mRangeNear) * 0.5f);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    // The layers are drawn from the farthest to the nearest one, starting at the distance the
    // range begins with.
    const bool is_linear = unit.mLayerDistNonlinear == 1.0f;
    for (s32 i = unit.mLayerNumber - 1; i >= 0; --i) {
        const f32 layer_index = static_cast<f32>(static_cast<u32>(i));
        const f32 ratio = layer_index / static_cast<f32>(unit.mLayerNumber - 1);
        const f32 dist =
            range_near +
            range_span * (is_linear ? ratio : sead::Mathf::pow(ratio, unit.mLayerDistNonlinear));
        if (view.mNear >= dist)
            break;

        const f32 biased_dist = dist + cDebugLayerDepthBias;
        const sead::Vector4f depth_slice(biased_dist * view.mDepthScaleX,
                                         biased_dist * view.mDepthScaleY, biased_dist, layer_index);

        uniform = program->getUniform(2);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &depth_slice);

        drawQuadTriangle(draw_context);
    }

    view.mRenderTargetColor.invalidateGPUCache(draw_context);
}

// NON_MATCHING: codegen only. The same program variation, render state, samplers, uniforms and the
// single full-screen draw are set up in the same order with the same values; only the clip-to-uv
// projection multiply is emitted as a call to the shared matrix multiply instead of being inlined
// and vectorised with its constant matrix, and the shadow matrix loop and the temporaries are
// scheduled and allocated differently.
void VolumeMask::drawRayMarch(DrawContext* draw_context, u32 view_index, u32 unit_index) const {
    View& view = mViews[view_index];
    const Unit& unit = mUnits[unit_index];

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cVolumeMaskRayMarchProgramIndex);
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
        program->getVariationMacros();
    program = program->getVariation(macros[0].mVariationNum * view.mShadowNum +
                                    unit.mShadowmapPcfType * macros[1].mVariationNum);

    // The ray march writes the intermediate layer the blur reads and the mask is built from.
    bindRenderBuffer(draw_context, view_index, view.mLayerTextures[unit_index], nullptr,
                     GPUMemVoidAddr(), 0, true);

    {
        sead::Viewport viewport(view.mRenderBuffer);
        view.mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor,
                                     sead::Color4f::cBlack, 1.0f, 0, viewport, true);
    }

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));
    graphics_context.apply(draw_context);

    const TextureSampler* shadow_sampler =
        mCommonConfig.mShadowmapReduceLevel == 0 ? view.mShadowSampler : &view.mTempSampler;

    // The ray march reconstructs the positions of the layer in the world space the inverse view
    // maps into, so the shadow projections are moved into that space as well.
    sead::Matrix44f shadow_matrices[View::cShadowNum];
    for (s32 i = 0; i < view.mShadowNum; ++i)
        shadow_matrices[i].setMul(view.mShadowProjections[i], view.mInvView);

    // The ray march addresses the layers in the texture space of the mask, whose axes are the clip
    // space of the projection biased into [0, 1].
    sead::Matrix44f ray_march_projection;
    ray_march_projection.setMul(cClipToMaskUvMatrix, view.mProjection);

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(10);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 16, &ray_march_projection);

    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 12, &view.mInvView);

    const f32 layer_step = 1.0f / static_cast<f32>(unit.mLayerNumber - 1);
    const sead::Vector4f depth_range(layer_step, view.mNear, view.mFar,
                                     1.0f - view.mNear / view.mFar);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &depth_range);

    const s32 layer_num = unit.mLayerNumber;
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &layer_num);

    const TextureData& shadow_texture = shadow_sampler->getTextureData();
    const u32 shadow_width = sead::Mathu::max(static_cast<u32>(shadow_texture.getWidth()), 1u);
    const u32 shadow_height =
        sead::Mathi::max(shadow_texture.getMinHeight_(), shadow_texture.getHeight());
    const sead::Vector2f inv_shadow_size(1.0f / static_cast<f32>(shadow_width),
                                         1.0f / static_cast<f32>(shadow_height));
    uniform = program->getUniform(9);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &inv_shadow_size);

    const sead::Vector2f shadow_amp(unit.mShadowmapAmpHigh - unit.mShadowmapAmpLow,
                                    unit.mShadowmapAmpLow);
    uniform = program->getUniform(8);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &shadow_amp);

    const s32 shadow_num = view.mShadowNum;

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, shadow_num ? shadow_num * 16 : 16, shadow_matrices);

    uniform = program->getUniform(7);
    if (uniform->isValid()) {
        sead::Vector4f shadow_amps[View::cShadowNum];
        for (s32 i = 0; i < shadow_num; ++i) {
            shadow_amps[i].x = view.mShadowAmp[i];
            shadow_amps[i].y = 0.0f;
            shadow_amps[i].z = 0.0f;
            shadow_amps[i].w = 0.0f;
        }
        uniform->setUniformNVN(draw_context, shadow_num == 1 ? 1 : shadow_num * 4, shadow_amps);
    }

    // The reduced depth of the layer is sampled with bilinear filtering.
    view.mDepthSampler.mSamplerObject.mMagFilter = 1;
    view.mDepthSampler.mSamplerObject.mMinFilter = 1;
    view.mDepthSampler.mSamplerObject.mMipFilter = 2;
    view.mDepthSampler.setDirtyFlag(4);
    view.mDepthSampler.applyTextureData(*view.mMipTextures[unit.mLayerReduceLevel]);

    shadow_sampler->activate(draw_context, program->getSamplerLocation(1), -1, false);
    view.mDepthSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    // The layer positions start at the near plane of the range and step by the range divided by
    // the number of layers; the shader walks the layers itself.
    const f32 range_near = unit.mAutoAdjustNear && view.mNear > 0.0f ? view.mNear : unit.mRangeNear;
    const f32 range_span =
        sead::Mathf::max(unit.mRangeFar - range_near, (unit.mRangeFar - unit.mRangeNear) * 0.5f);
    const f32 range_step = range_span / static_cast<f32>(unit.mLayerNumber - 1);
    const sead::Vector4f depth_params(view.mDepthScaleX, view.mDepthScaleY, range_step,
                                      range_near + cDebugLayerDepthBias);

    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &depth_params);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawQuadTriangle(draw_context);

    view.mRenderTargetColor.invalidateGPUCache(draw_context);
}

// NON_MATCHING: codegen only. The same graphics state, temporary texture, viewport, sampler state,
// render targets and two gaussian passes are set up in the same order with the same values; only
// the two adjacent depth sampler filter fields are written with one wider store instead of two
// separate ones, and the temporaries and the registers are allocated differently.
void VolumeMask::drawBlur(DrawContext* draw_context, u32 view_index, u32 unit_index) const {
    View& view = mViews[view_index];
    const Unit& unit = mUnits[unit_index];

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));
    graphics_context.apply(draw_context);

    const TextureData* layer_texture = view.mLayerTextures[unit_index];
    const u32 width = sead::Mathu::max(static_cast<u32>(layer_texture->getWidth()), 1u);
    const u32 height = sead::Mathi::max(layer_texture->getMinHeight_(), layer_texture->getHeight());

    // The blur renders through a temporary texture it frees again once the mask is built.
    TextureData* temp_texture = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, sead::SafeString("volume mask - temp depth"),
        static_cast<TextureFormat>(mFormat), width, height, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    sead::Viewport viewport;
    viewport.set(sead::Vector2f::zero,
                 sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));

    // The layer is sampled with bilinear filtering.
    view.mDepthSampler.mSamplerObject.mMagFilter = 1;
    view.mDepthSampler.mSamplerObject.mMinFilter = 1;
    view.mDepthSampler.mSamplerObject.mMipFilter = 2;
    view.mDepthSampler.setDirtyFlag(4);
    view.mDepthSampler.applyTextureData(*layer_texture);

    // The horizontal pass filters the layer into the temporary texture, the vertical one filters
    // the temporary texture into the mask.
    bindRenderBuffer(draw_context, view_index, temp_texture, nullptr, GPUMemVoidAddr(), 0, true);
    utl::ImageFilter2D::drawGaussian(
        draw_context, view.mDepthSampler, viewport,
        static_cast<utl::ImageFilter2D::GaussianKernel>(unit.mGaussianKernel), true, true,
        sead::Vector2f::zero);
    view.mRenderTargetColor.invalidateGPUCache(draw_context);

    view.mDepthSampler.applyTextureData(*temp_texture);
    bindRenderBuffer(draw_context, view_index, view.mMaskTextures[unit_index], nullptr,
                     GPUMemVoidAddr(), 0, true);
    utl::ImageFilter2D::drawGaussian(
        draw_context, view.mDepthSampler, viewport,
        static_cast<utl::ImageFilter2D::GaussianKernel>(unit.mGaussianKernel), false, true,
        sead::Vector2f::zero);
    view.mRenderTargetColor.invalidateGPUCache(draw_context);

    utl::DynamicTextureAllocator::instance()->free(temp_texture);
}

void VolumeMask::draw(DrawContext* draw_context, u32 view_index,
                      const TextureSampler& depth_sampler) const {
    if (!isEnable())
        return;

    const View& view = mViews[view_index];
    if (!view.mIsEnable)
        return;

    allocateTempTexture(draw_context, view_index);
    drawReduceDepth(draw_context, view_index, depth_sampler);
    drawReduceShadow(draw_context, view_index);

    for (s32 i = 0; i < mUnits.size(); ++i) {
        if (!mUnits[i].mEnable)
            continue;

        if (mIsUseRayMarch != 0)
            drawRayMarch(draw_context, view_index, i);
        else
            drawLayer(draw_context, view_index, i);

        drawBlur(draw_context, view_index, i);
    }

    // The debug texture page entries of a layer are empty in the release build: the names of its
    // mask, raw and depth textures are only formatted and then dropped.
    const char* const cTextureNames[] = {"%d : mask", "%d : raw", "%d : depth"};
    for (s32 i = 0; i < mUnits.size(); ++i) {
        for (const char* name : cTextureNames)
            sead::FormatFixedSafeString<32>(name, i);
    }

    releaseTempTexture(view_index);
}

// NON_MATCHING: the same program variation, sampler state, uniforms and draw calls are set up in
// the same order with the same values. Only the code generation differs: the projection product of
// the debug view is evaluated one row at a time instead of loading both matrices up front, the
// size of the projection uniform of a view without shadow maps is selected inline instead of
// branching around it, and the registers are allocated differently.
void VolumeMask::drawDebug(DrawContext* draw_context, u32 view_index, u32 unit_index,
                           const sead::Matrix34f& mtx) const {
    if (!isEnable())
        return;

    const View& view = mViews[view_index];
    if (!view.mIsEnable)
        return;

    const Unit& unit = mUnits[unit_index];
    if (!unit.mEnable)
        return;

    if (mIsDebug == 0)
        return;

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cVolumeMaskDebugProgramIndex);
    program =
        program->getVariation(program->getVariationMacros()[0].mVariationNum * view.mShadowNum);

    // The debug view draws the depth slices of the layers as blended quads.
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_LESS));
    graphics_context.setBlendEnable(0, true);
    graphics_context.setBlendFactor(
        0, static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_ALPHA),
        static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE));
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));
    graphics_context.apply(draw_context);

    sead::Matrix44f transform;
    transform.setMul(view.mProjection, mtx);

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(10);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 16, &transform);

    uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 12, &view.mInvView);

    const s32 layer_num = unit.mLayerNumber;
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &layer_num);

    const TextureData& shadow_texture = view.mShadowSampler->getTextureData();
    const u32 shadow_width = sead::Mathu::max(shadow_texture.getWidth(), 1u);
    const u32 shadow_height =
        sead::Mathi::max(shadow_texture.getMinHeight_(), shadow_texture.getHeight());
    const sead::Vector2f inv_shadow_size(1.0f / static_cast<f32>(shadow_width),
                                         1.0f / static_cast<f32>(shadow_height));
    uniform = program->getUniform(9);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &inv_shadow_size);

    const sead::Vector2f shadow_amp(unit.mShadowmapAmpHigh - unit.mShadowmapAmpLow,
                                    unit.mShadowmapAmpLow);
    uniform = program->getUniform(8);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &shadow_amp);

    const s32 shadow_num = view.mShadowNum;

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, shadow_num ? shadow_num * 16 : 16,
                               view.mShadowProjections);

    uniform = program->getUniform(7);
    if (uniform->isValid() && shadow_num != 0) {
        sead::Vector4f shadow_amps[View::cShadowNum];
        for (s32 i = 0; i < shadow_num; ++i) {
            shadow_amps[i].x = view.mShadowAmp[i];
            shadow_amps[i].y = 0.0f;
            shadow_amps[i].z = 0.0f;
            shadow_amps[i].w = 0.0f;
        }
        uniform->setUniformNVN(draw_context, shadow_num == 1 ? 1 : shadow_num * 4, shadow_amps);
    }

    view.mShadowSampler->activate(draw_context, program->getSamplerLocation(1), -1, false);
    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);

    // The layers are drawn from the farthest to the nearest one, starting at the distance the
    // range begins with.
    const f32 range_near = unit.mAutoAdjustNear && view.mNear > 0.0f ? view.mNear : unit.mRangeNear;
    const f32 range_span =
        sead::Mathf::max(unit.mRangeFar - range_near, (unit.mRangeFar - unit.mRangeNear) * 0.5f);
    const f32 layer_step = 1.0f / static_cast<f32>(unit.mLayerNumber - 1);

    sead::Vector4f depth_range(1.0f, view.mNear, view.mFar, 1.0f - view.mNear / view.mFar);

    const bool is_linear = unit.mLayerDistNonlinear == 1.0f;
    for (s32 i = unit.mLayerNumber - 1; i >= 0; --i) {
        const f32 layer_index = static_cast<f32>(static_cast<u32>(i));
        const f32 ratio = is_linear ? layer_index / static_cast<f32>(unit.mLayerNumber - 1) :
                                      layer_index * layer_step;
        const f32 dist =
            range_near +
            range_span * (is_linear ? ratio : sead::Mathf::pow(ratio, unit.mLayerDistNonlinear));
        if (view.mNear >= dist)
            break;

        const f32 biased_dist = dist + cDebugLayerDepthBias;
        const sead::Vector4f depth_slice(biased_dist * view.mDepthScaleX,
                                         biased_dist * view.mDepthScaleY, biased_dist, layer_index);

        depth_range.x = mIsDebugHighlightLayer != 0 && (i == 0 || i + 1 == unit.mLayerNumber ||
                                                        i == unit.mLayerNumber / 2) ?
                            1.0f :
                            layer_step;

        uniform = program->getUniform(3);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &depth_range);

        uniform = program->getUniform(2);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &depth_slice);

        const IndexStream& index_stream =
            utl::PrimitiveShape::instance()->getQuadIdxStream(utl::PrimitiveShape::DrawType::Solid);
        if (index_stream.getNumIndices() != 0) {
            nvnCommandBufferDrawElements(
                draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                index_stream.getDrawPrimitive(),
                static_cast<NVNindexType>(index_stream.getFormat()), index_stream.getNumIndices(),
                nvnBufferGetAddress(index_stream.getBufferObj()));
        }
    }
}

void VolumeMask::postRead_() {
    mCommonConfig.mShadowmapReduceLevel = mShadowmapReduceLevelParam.ref();
    mCommonConfig.mIsDepthConvolveMax = mIsDepthConvolveMaxParam.ref();
    mCommonConfig.mIsShadowConvolveMax = mIsShadowConvolveMaxParam.ref();

    for (s32 i = 0; i < mUnitParameters.size(); ++i) {
        UnitParameter& param = mUnitParameters[i];
        Unit& unit = mUnits[i];

        unit.mEnable = param.mEnable.ref();
        unit.mAutoAdjustNear = param.mAutoAdjustNear.ref();
        unit.mLayerReduceLevel =
            static_cast<u8>(sead::Mathi::min(param.mLayerReduceLevel.ref(), 5));
        unit.mLayerNumber = static_cast<u16>(param.mLayerNumber.ref());
        unit.mLayerDistNonlinear = param.mLayerDistNonlinear.ref();
        unit.mShadowmapAmpLow = param.mShadowmapAmpLow.ref();
        unit.mShadowmapAmpHigh = param.mShadowmapAmpHigh.ref();
        unit.mShadowmapPcfType = static_cast<u8>(param.mShadowmapPcfType.ref());
        unit.mRangeNear = param.mRangeNear.ref();
        unit.mRangeFar = param.mRangeFar.ref();
        unit.mGaussianKernel = static_cast<u8>(param.mGaussianKernel.ref());
        unit.mRenderMaskColor = param.mRenderMaskColor.ref();

        if (sead::Mathf::abs(unit.mLayerDistNonlinear - 1.0f) < 0.01f)
            unit.mLayerDistNonlinear = 1.0f;
    }
}

}  // namespace agl::fx
