#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <gfx/seadViewport.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglViewFrustumCulling.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

class FlareFilterParameter {
public:
    FlareFilterParameter();
    virtual ~FlareFilterParameter();

    void initialize(utl::IParameterObj* param_obj, sead::Heap* heap);

private:
    utl::Parameter<sead::Color4f> mColor;                     // 0x08
    utl::Parameter<bool> mBlurAfterFlare;                     // 0x30
    utl::Parameter<bool> mIsEnableThreshold;                  // 0x50
    utl::Parameter<f32> mThreshold;                           // 0x70
    utl::Parameter<s32> mGhostNum;                            // 0x90
    utl::Parameter<f32> mGhostDispersal;                      // 0xb0
    sead::Buffer<utl::Parameter<sead::Color4f>> mGhostColor;  // 0xd0
    utl::Parameter<bool> mIsEnableHalo;                       // 0xe0
    utl::Parameter<f32> mHaloWidth;                           // 0x100
    utl::Parameter<sead::Color4f> mHaloColor;                 // 0x120
    utl::Parameter<bool> mIsEnableChromaDistortion;           // 0x148
    utl::Parameter<sead::Vector3f> mChromaDistortion;         // 0x168
    utl::Parameter<f32> mChromaDistortionScale;               // 0x190
};

static_assert(sizeof(FlareFilterParameter) == 0x1b0);

/// The lens flare post effect.
class FlareFilter : public utl::ContextParameterBuffer<FlareFilter, FlareFilterParameter> {
public:
    /// One render target that a flare texture is referred into.
    class Tex {
    public:
        void refer(DrawContext* draw_context, const TextureData* texture_data) const;

        mutable const TextureData* mTextureData = nullptr;  // 0x000
        mutable TextureSampler mTextureSampler;             // 0x008
        mutable RenderBuffer mRenderBuffer;                 // 0x178
        mutable RenderTargetColor mRenderTargetColor;       // 0x1e0
        mutable RenderTargetDepth mRenderTargetDepth;       // 0x358
        mutable sead::Viewport mViewport;                   // 0x4d0
        mutable u32 mWidth;                                 // 0x4f8
        mutable u32 mHeight;                                // 0x4fc
        u8 _500 = 0;                                        // 0x500
        mutable bool mIsDepth = false;                      // 0x501
        u8 _502 = 0;                                        // 0x502
        u8 _503[0x508 - 0x503];                             // 0x503
    };

    KSYS_CHECK_SIZE_NX150(Tex, 0x508);

    /// One view's worth of flare textures.
    class Context : public cull::ViewFrustumCulling {
    public:
        Context();
        ~Context();

        // The flare render targets are embedded in the context, so there is nothing to allocate.
        void initialize(sead::Heap*) {}

        Tex mTex[6];  // 0x238
    };

    KSYS_CHECK_SIZE_NX150(Context, 0x2068);

    FlareFilter();
    ~FlareFilter();

    sead::Buffer<Context> mContexts;                         // 0x1e0
    sead::Buffer<FlareFilterParameter*> mContextParameters;  // 0x1f0
    sead::Buffer<FlareFilterParameter> mParameterBuffer;     // 0x200
    utl::IParameterIO mParameterIO;                          // 0x210
    u8 _3e0[0x508 - 0x3e0];                                  // 0x3e0
};

}  // namespace pfx
}  // namespace agl
