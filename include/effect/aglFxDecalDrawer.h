#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class TextureData;

namespace fx {

class DecalBase;

/// Draws the decals of one model scene into a decal buffer that is resolved onto the screen
/// afterwards. Each context owns the render buffer, the render targets and the samplers of one
/// view.
class DecalDrawer : public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// The buffer resolution a decal is drawn at.
    enum cResolutionMode {
        cResolutionMode_Full = 0,
        cResolutionMode_Half = 1,
        cResolutionMode_Quarter = 2,
    };

    /// The render targets and samplers of one draw context.
    class Context {
    public:
        /* 0x000 */ TextureSampler mSamplers[2];
        /// The decal buffer that the decals are drawn into; allocated on first use.
        /* 0x2e0 */ TextureData* mTextureData;
        /* 0x2e8 */ RenderBuffer mRenderBuffer;
        /* 0x350 */ RenderTargetColor mRenderTargetColor;
        /* 0x4c8 */ RenderTargetDepth mRenderTargetDepth;
        /// Whether the decal buffer of mTextureData has been created.
        /* 0x640 */ bool mIsBufferCreated;
        /// Set whenever the dynamic decal texture is released.
        /* 0x641 */ bool mIsTextureReleased;
        /// The flag of the resolution mode the decal buffer was created at; -1 until the first
        /// pre-draw.
        /* 0x644 */ s32 mResolutionFlags;
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x648);

    DecalDrawer();
    ~DecalDrawer() override;

    void initialize(s32 num, sead::Heap* heap);

    /// The buffer resolution the decals are drawn at.
    cResolutionMode getResolutionMode() const {
        return static_cast<cResolutionMode>(mResolutionMode.ref());
    }

    /// Whether the decals are drawn at all.
    bool isEnable() const { return mEnable.ref(); }

    /// Does nothing on this platform; the decal data lives entirely in the GPU buffers.
    void calcGPU(s32 index) const;
    void release(s32 index) const;
    void clearDecalBuffer(DrawContext* draw_context, s32 index) const;
    void preDraw(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth) const;
    void preDrawAo(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth,
                   const TextureData* ao_texture) const;
    /// Does nothing on this platform.
    void postDrawAo(DrawContext* draw_context, s32 index, const TextureData* ao_texture) const;
    /// Draws the decals through the given decal object. texture1 is applied to the sampler the
    /// decals draw with; texture0 is not used by this build.
    void draw(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth,
              const TextureData* texture0, const TextureData* texture1, DecalBase* decal) const;
    /// Does nothing on this platform.
    void postDraw(DrawContext* draw_context, s32 index) const;

private:
    mutable sead::Buffer<Context> mContexts;  // 0x1d8
    u32 _1e8 = 0;                             // 0x1e8
    utl::DebugTexturePage mDebugTexturePage;  // 0x1f0
    utl::ParameterObj mParamObj;              // 0x430
    utl::Parameter<bool> mEnable;             // 0x460
    utl::Parameter<int> mResolutionMode;      // 0x480
    u8 _4a0[0x08];                            // 0x4a0
};

KSYS_CHECK_SIZE_NX150(DecalDrawer, 0x4a8);

}  // namespace fx
}  // namespace agl
