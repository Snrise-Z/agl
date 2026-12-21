#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterList.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::fx {

/// The volume mask post effect. It builds a screen-space volume the shader ray-marches and
/// projects a shadow map into.
class VolumeMask : public utl::IParameterIO, public sead::hostio::Node {
public:
    /// The number of views and layers the effect is created for.
    struct InitializeArg {
        /* 0x00 */ s32 mNumViews;
        /* 0x04 */ s32 mNumLayers;
    };

    /// The parameters of one layer. The layer contains the parameters that describe its shape,
    /// blending, shadow mapping and debug rendering.
    class UnitParameter : public utl::ParameterObj {
    public:
        UnitParameter();

        /* 0x30 */ utl::Parameter<bool> mEnable;
        /* 0x50 */ utl::Parameter<bool> mAutoAdjustNear;
        /* 0x70 */ utl::Parameter<s32> mLayerReduceLevel;
        /* 0x90 */ utl::Parameter<s32> mLayerNumber;
        /* 0xb0 */ utl::Parameter<f32> mLayerDistNonlinear;
        /* 0xd0 */ utl::Parameter<f32> mShadowmapAmpLow;
        /* 0xf0 */ utl::Parameter<f32> mShadowmapAmpHigh;
        /* 0x110 */ utl::Parameter<s32> mShadowmapPcfType;
        /* 0x130 */ utl::Parameter<f32> mRangeNear;
        /* 0x150 */ utl::Parameter<f32> mRangeFar;
        /* 0x170 */ utl::Parameter<s32> mGaussianKernel;
        /* 0x190 */ utl::Parameter<sead::Color4f> mRenderMaskColor;
    };
    KSYS_CHECK_SIZE_NX150(UnitParameter, 0x1b8);

    /// The part of a layer's parameters the draws read: the same values as UnitParameter, in the
    /// narrow form the shader constants use.
    struct Unit {
        /* 0x00 */ bool mEnable = true;
        /* 0x01 */ bool mAutoAdjustNear = false;
        /* 0x02 */ u16 mLayerNumber = 0x100;
        /* 0x04 */ u8 mLayerReduceLevel = 3;
        /* 0x05 */ u8 mShadowmapPcfType = 0;
        /* 0x06 */ u8 mGaussianKernel = 3;
        /* 0x08 */ f32 mLayerDistNonlinear = 1.0f;
        /* 0x0c */ f32 mRangeNear = 1.0f;
        /* 0x10 */ f32 mRangeFar = 25.0f;
        /* 0x14 */ f32 mShadowmapAmpLow = -1.0f;
        /* 0x18 */ f32 mShadowmapAmpHigh = 2.0f;
        /* 0x1c */ sead::Color4f mRenderMaskColor = sead::Color4f(1.0f, 0.788f, 0.46f, 1.0f);
    };
    KSYS_CHECK_SIZE_NX150(Unit, 0x2c);

    /// The render state of one view: the mask and reduction textures of every layer, the view and
    /// shadow matrices the ray march uses and the frame buffer it binds.
    struct View {
        /// The number of shadow map slots the ray march can reference at once.
        static constexpr u32 cShadowNum = 4;

        /* 0x000 */ bool mIsEnable = true;
        /* 0x008 */ sead::Buffer<TextureSampler> mMaskSamplers;
        /* 0x018 */ sead::Buffer<TextureData*> mMaskTextures;
        /* 0x028 */ s32 mWidth = 1;
        /* 0x02c */ s32 mHeight = 1;
        /* 0x030 */ sead::Matrix44f mProjection = sead::Matrix44f::ident;
        /* 0x070 */ sead::Matrix34f mView = sead::Matrix34f::ident;
        /* 0x0a0 */ f32 mNear = 1.0f;
        /* 0x0a4 */ f32 mFar = 10000.0f;
        /* 0x0a8 */ const TextureSampler* mShadowSampler = nullptr;
        /* 0x0b0 */ sead::Matrix44f mShadowProjections[cShadowNum] = {
            sead::Matrix44f::zero, sead::Matrix44f::zero, sead::Matrix44f::zero,
            sead::Matrix44f::zero};
        /* 0x1b0 */ f32 mShadowAmp[cShadowNum] = {};
        /* 0x1c0 */ s32 mShadowNum = 0;
        /// The x and y factors the ray march converts a depth with.
        /* 0x1c4 */ f32 mDepthScaleX = 1.0f;
        /* 0x1c8 */ f32 mDepthScaleY = 1.0f;
        /* 0x1cc */ sead::Matrix34f mInvView = sead::Matrix34f::ident;
        /* 0x200 */ sead::Buffer<TextureSampler> mLayerSamplers;
        /* 0x210 */ sead::Buffer<TextureData*> mLayerTextures;
        /// The reduced depth textures of the layers, one per reduction level.
        /* 0x220 */ TextureData* mMipTextures[6];
        /// The GPU memory of mMipTextures.
        /* 0x250 */ GPUMemAddrBase mMipAddresses[6];
        /* 0x2e0 */ TextureData* mTempTexture = nullptr;
        /* 0x2e8 */ TextureSampler mTempSampler;
        /* 0x458 */ RenderBuffer mRenderBuffer;
        /* 0x4c0 */ RenderTargetColor mRenderTargetColor;
        /* 0x638 */ RenderTargetDepth mRenderTargetDepth;
        /* 0x7b0 */ TextureSampler mDepthSampler;
    };
    KSYS_CHECK_SIZE_NX150(View, 0x920);

    /// The common runtime settings reflectCommonConfig mirrors into the parameters.
    struct CommonConfig {
        /* 0x00 */ s32 mShadowmapReduceLevel = 2;
        /* 0x04 */ bool mIsDepthConvolveMax = false;
        /* 0x05 */ bool mIsShadowConvolveMax = true;
    };

    VolumeMask();
    virtual ~VolumeMask();

    /// Creates the per-view render state, the per-layer configs and parameters and the debug
    /// texture page of the effect.
    void initialize(const InitializeArg& arg, sead::Heap* heap);
    void reflectCommonConfig();
    void reflectUnitConfig(u32 unit);
    void postRead_() override;

    /// Sets the size of the mask a view renders.
    void setRenderInfo(u32 view_index, u32 width, u32 height);
    /// Sets the shadow maps a view samples: the number of maps, their sampler, the light
    /// projections of each map and the amplitudes the shadow value is remapped with.
    void setShadowMap(u32 view_index, u32 num, const TextureSampler& sampler,
                      const sead::Matrix44f* projections, const f32* amps);
    /// Sets the camera a view is rendered from.
    void setViewInfo(u32 view_index, const sead::Matrix44f& projection, const sead::Matrix34f& view,
                     f32 near, f32 far);

    /// Allocates the mask texture of every layer of a view and binds it to the sampler of the
    /// layer.
    void allocateMaskTexture(DrawContext* draw_context, u32 view_index);
    /// Releases the mask textures of the layers of a view.
    void releaseMaskTexture(u32 view_index);
    /// Allocates the temporary textures a view is rendered into.
    void allocateTempTexture(DrawContext* draw_context, u32 view_index) const;
    /// Releases the temporary textures a view is rendered into.
    void releaseTempTexture(u32 view_index) const;

    /// Draws the volume mask of a view, reading the depth of the scene from @a depth_sampler.
    void draw(DrawContext* draw_context, u32 view_index, const TextureSampler& depth_sampler) const;
    /// Draws the debug representation of one layer of a view.
    void drawDebug(DrawContext* draw_context, u32 view_index, u32 unit_index,
                   const sead::Matrix34f& mtx) const;

    /// Reduces the depth of the scene into the depth textures of the layers.
    void drawReduceDepth(DrawContext* draw_context, u32 view_index,
                         const TextureSampler& depth_sampler) const;
    /// Reduces the shadow maps of the view into the shadow textures of the layers.
    void drawReduceShadow(DrawContext* draw_context, u32 view_index) const;
    /// Builds the mask of one layer by projecting its depth slice.
    void drawLayer(DrawContext* draw_context, u32 view_index, u32 unit_index) const;
    /// Builds the mask of one layer by ray marching its depth slice.
    void drawRayMarch(DrawContext* draw_context, u32 view_index, u32 unit_index) const;
    /// Blurs the mask of one layer.
    void drawBlur(DrawContext* draw_context, u32 view_index, u32 unit_index) const;

    /// Binds the frame buffer a draw of one layer renders into. @a depth_address is the HiZ buffer
    /// of the depth target, @a array_slice the slice of it that is rendered into and
    /// @a apply_viewport whether the matching viewport is applied after binding.
    void bindRenderBuffer(DrawContext* draw_context, u32 view_index, TextureData* layer_texture,
                          TextureData* depth_texture, GPUMemVoidAddr depth_address, u32 array_slice,
                          bool apply_viewport) const;

    /// Whether the volume mask is enabled.
    bool isEnable() const { return mEnable.ref(); }

private:
    /* 0x1d8 */ utl::ParameterList mParameterList;
    /* 0x220 */ CommonConfig mCommonConfig;
    /// The per-layer runtime configs.
    /* 0x228 */ sead::Buffer<Unit> mUnits;
    /* 0x238 */ mutable sead::Buffer<View> mViews;
    /* 0x248 */ u32 mFormat;
    /* 0x24c */ u32 _24c;
    /// Whether draw builds the mask by ray marching the depth of the scene instead of projecting
    /// the layers.
    /* 0x250 */ u8 mIsUseRayMarch;
    /* 0x251 */ u8 _251[3];
    /// Whether drawDebug draws the effect at all.
    /* 0x254 */ u8 mIsDebug;
    /// Whether drawDebug draws the first, the middle and the last layer with a full weight.
    /* 0x255 */ u8 mIsDebugHighlightLayer;
    /* 0x256 */ u16 _256;
    /* 0x258 */ utl::DebugTexturePage mDebugTexturePage;
    /// The parameter object the common parameters are mounted under.
    /* 0x498 */ utl::ParameterObj mCommonParamObj = {};
    /* 0x4c8 */ utl::Parameter<bool> mEnable = {};
    /* 0x4e8 */ utl::Parameter<s32> mShadowmapReduceLevelParam = {};
    /* 0x508 */ utl::Parameter<bool> mIsDepthConvolveMaxParam = {};
    /* 0x528 */ utl::Parameter<bool> mIsShadowConvolveMaxParam = {};
    /// The per-layer parameters.
    /* 0x548 */ sead::Buffer<UnitParameter> mUnitParameters;
};

KSYS_CHECK_SIZE_NX150(VolumeMask, 0x558);

}  // namespace agl::fx
