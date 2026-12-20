#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadCamera.h>
#include <gfx/seadProjection.h>
#include <math/seadBoundBox.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureEnum.h"
#include "utility/aglPrimitiveTexture.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::sdw {

/// The depth shadow of the static objects of a scene. It renders the depth of the scene into a
/// depth map once, builds the variance shadow map from it and blurs it into the map the models
/// sample the shadow through.
class StaticDepthShadow {
public:
    /// The settings the shadow is created with.
    struct CreateArg {
        CreateArg();

        s32 mWidth;            // 0x00
        s32 mDepthFormat;      // 0x04
        s32 mShadowMapFormat;  // 0x08
    };

    StaticDepthShadow();
    virtual ~StaticDepthShadow();

    /// Allocates the GPU memory of the variance shadow map and sets up the debug textures.
    void initialize(const CreateArg& arg, sead::Heap* heap);

    /// Fits the light camera and its projection to the shadow box.
    void updateShadowMatrix();

    /// Allocates the depth map and binds the render buffers the shadow is drawn into.
    void begin(DrawContext* draw_context) const;
    /// Draws the variance shadow map, the mean and the variance of the depth, from the depth map.
    void drawVarianceShadowMap_(DrawContext* draw_context) const;
    /// Blurs one channel of the variance shadow map: \a blur_mode 0 the mean, 1 the variance.
    void drawBlur_(DrawContext* draw_context, s32 blur_mode) const;
    /// Builds and blurs the variance shadow map, then releases the buffers of the frame.
    void end(DrawContext* draw_context) const;
    /// Draws the light camera and its projection.
    void drawDebug(DrawContext* draw_context, const sead::Matrix34f& view_matrix,
                   const sead::Matrix44f& projection_matrix) const;

    /// Whether the shadow is drawn; the scene sets it while the shadow is part of the config.
    mutable bool mIsEnable = true;  // 0x008

    /// The depth map: the render buffer, the target, the sampler and the texture of the frame.
    mutable RenderBuffer mDepthRenderBuffer;      // 0x010
    mutable RenderTargetDepth mDepthTarget;       // 0x078
    mutable TextureSampler mDepthSampler;         // 0x1f0
    mutable TextureData* mDepthBuffer = nullptr;  // 0x360

    /// The temporary map the blur passes write one channel of the variance shadow map into.
    mutable TextureData* mVarianceBuffer = nullptr;  // 0x368

    /// The variance shadow map: its render buffer, target and sampler.
    mutable RenderBuffer mVarianceRenderBuffer;  // 0x370
    mutable RenderTargetColor mVarianceTarget;   // 0x3d8
    mutable TextureSampler mVarianceSampler;     // 0x550

    /// The render buffer, target and sampler of the temporary map of the blur passes.
    mutable RenderBuffer mBlurRenderBuffer;  // 0x6c0
    mutable RenderTargetColor mBlurTarget;   // 0x728
    mutable TextureSampler mBlurSampler;     // 0x8a0

    /// The variance shadow map and the GPU memory it lives in.
    mutable TextureData mVarianceTexture;  // 0xa10
    GPUMemAddrBase mTextureMemAddr;        // 0xb38

    /// The camera and the projection the shadow is rendered with.
    sead::LookAtCamera mCamera;         // 0xb50
    sead::OrthoProjection mProjection;  // 0xbb0
    /// The projection and the view of the light camera, biased into the texture space.
    sead::Matrix44f mShadowMatrix =
        sead::Matrix44f(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                        0.0f, 0.0f, 0.0f, 1.0f);  // 0xc60

    /// How many times the variance shadow map is blurred.
    s32 mBlurNum = 3;  // 0xca0
    /// The width and height of the depth map.
    s32 mDepthMapSize = 512;  // 0xca4
    /// The width and height of the variance shadow map.
    s32 mVarianceMapSize = 512;  // 0xca8
    /// The box the shadow covers, in world space.
    sead::BoundBox3f mShadowBox =
        sead::BoundBox3f(-500.0f, 0.0f, -500.0f, 500.0f, 500.0f, 500.0f);  // 0xcac
    /// The direction from the center of the shadow box the light comes from.
    sead::Vector3f mLightDir = sead::Vector3f(1.0f, -4.0f, -1.0f);  // 0xcc4
    /// The near and far depth of the projection.
    f32 mNear = 1.0f;  // 0xcd0
    f32 mFar = 10.0f;  // 0xcd4
    /// The format of the depth map and of the variance shadow map.
    s32 mDepthFormat = static_cast<s32>(TextureFormat::cTextureFormat_Depth_16);           // 0xcd8
    s32 mShadowMapFormat = static_cast<s32>(TextureFormat::cTextureFormat_R16_G16_uNorm);  // 0xcdc
    /// Whether the shadow stays enabled after the shadow pass; the scene draws it even without
    /// the config feature while this is set.
    bool mIsEnableAlways = false;  // 0xce0
    /// Whether drawDebug draws the light camera and its projection.
    bool mIsDrawDebug = false;  // 0xce1
    /// The debug textures of the shadow.
    utl::DebugTexturePage mDebugTexturePage;  // 0xce8

    /// The settings the shadow was initialized with.
    CreateArg mCreateArg;  // 0xf28
    /// The sampler the scene reads the shadow through.
    mutable TextureSampler* mpCurrentSampler =
        utl::PrimitiveTexture::instance()->getTextureSampler(7);  // 0xf38
    /// The allocate type the dynamic textures of the shadow are allocated with.
    bool mIsAllocateMem2 = true;  // 0xf40
};
KSYS_CHECK_SIZE_NX150(StaticDepthShadow, 0xf48);

}  // namespace agl::sdw
