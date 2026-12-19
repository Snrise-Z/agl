#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <thread/seadAtomic.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureEnum.h"
#include "effect/aglFxDecalAo.h"
#include "effect/aglFxDecalAoObject.h"
#include "effect/aglFxDecalDrawer.h"
#include "utility/aglParameterIO.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace fx {

/// Manages the decal AO objects of one model scene.
class DecalAoMgr : public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// Bits of mFlags.
    enum Flag {
        Flag_Enable = 1 << 0,
        /// Draws the debug representation of every object.
        Flag_Debug = 1 << 30,
    };

    DecalAoMgr();
    ~DecalAoMgr() override;

    void initialize(s32 primNumMax, s32 maxObjectNum, s32 maxTextureNum, sead::Heap* heap);
    void initializeTextureAry(sead::Heap* heap, s32 width, s32 height, agl::TextureFormat format);
    void calc();
    void updateGPU();
    void calcGPU(s32 index, const sead::Matrix34f& mtx34, const sead::Matrix44f& mtx44, f32 a,
                 f32 b, f32 c, f32 d) const;
    void updateDecal_draw(agl::DrawContext* draw_context);
    /// Does nothing on this platform; the decals are drawn through updateDecal_draw.
    virtual void draw(agl::DrawContext* draw_context, s32 index) const;
    void drawDebug(agl::DrawContext* draw_context, s32 index) const;

    /// The single decal primitive all decal AO objects are added to.
    DecalAo& getDecalAo() { return mAo; }

private:
    /* 0x1d8 */ u32 mFlags;
    /// How many updateDecal_draw calls already started this frame; the first one draws.
    /* 0x1dc */ sead::Atomic<s32> mUpdateCount;
    /* 0x1e0 */ agl::utl::DebugTexturePage mDebugTexturePage;
    /// The single decal primitive all objects are added to.
    /* 0x420 */ DecalAo mAo;
    /// The decal AO objects of the scene.
    /* 0x11b0 */ sead::PtrArray<DecalAoObject> mObjects;
    /* 0x11c0 */ s32 mMaxObjectNum;
    /* 0x11c4 */ s32 mMaxTextureNum;
    /// The decal texture array the objects are rendered into.
    /* 0x11c8 */ agl::TextureData mTextureDataAry;
    /* 0x12f0 */ u32 mTextureAryFlags;
    /// Not used by the decompiled code yet.
    /* 0x12f8 */ agl::TextureData mTextureData;
    /// The image and mip memory of mTextureDataAry.
    /* 0x1420 */ agl::GPUMemAddrBase mImageMemAddr;
    /* 0x1438 */ agl::GPUMemAddrBase mMipMemAddr;
    /// Whether mTextureDataAry is an R8 texture that has a single channel.
    /* 0x1450 */ bool mIsR8Format;
    /* 0x1458 */ agl::RenderBuffer mRenderBuffer;
    /// The render target the objects draw their occlusion into.
    /* 0x14c0 */ agl::RenderTargetDepth mRenderTargetDepth;
    /// The sampler the object pass reads the dynamic texture with.
    /* 0x1638 */ agl::TextureSampler mTextureSampler;
    /// The objects that passed the visibility test in calc.
    /* 0x17a8 */ sead::PtrArray<DecalAoObject> mVisibleObjects;
};
KSYS_CHECK_SIZE_NX150(DecalAoMgr, 0x17b8);

}  // namespace fx
}  // namespace agl
