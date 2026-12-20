#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"
#include "effect/aglFxDecalBase.h"
#include "utility/aglParameterIO.h"

namespace sead {
class Heap;
}

namespace agl::fx {

/// Simple planar decals projected onto geometry.
class DecalSimple : public DecalBase, public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// One decal primitive.
    // TODO: the layout has not been decompiled yet.
    class PrimMat;

    DecalSimple();
    ~DecalSimple() override;

    void initialize(s32 primNumMax, bool isAo, sead::Heap* heap);
    void clearAllPrim();
    void calc();
    void addPrim(const sead::Vector3f& pos, const sead::Vector3f& angle, const sead::Vector3f& size,
                 sead::Color4f color, s32 texture_index, f32 alpha, bool isAo);
    void calcGPU(s32 index, const sead::Matrix34f& mtx34, const sead::Matrix44f& mtx44, f32 a,
                 f32 b, f32 c, f32 d) const;
    void draw(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth,
              const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const override;

    /// The sampler the decal reads its texture from.
    agl::TextureSampler& getTextureSampler() { return mTextureSampler; }

    /// Selects whether the decal is drawn as an AO decal.
    void setIsAo(s32 is_ao) { mIsAo = is_ao; }

protected:
    // The layout is taken from the constructor and the destructor of the class; only the members
    // in the gaps left below (_438 and _d70) are still unknown.
    /* 0x1e0 */ s32 mUniformBlockNum;
    /* 0x1e8 */ agl::UniformBlock* mUniformBlocks;
    /* 0x1f0 */ u32 mFlags;
    /* 0x1f8 */ agl::utl::DebugTexturePage mDebugTexturePage;
    /* 0x438 */ u8 _438[0x460 - 0x438];

public:
    /// Whether the decal texture has a single (red) channel.
    /* 0x460 */ s32 mIsR8Format;

protected:
    /* 0x464 */ u8 _464[0x468 - 0x464];
    /* 0x468 */ agl::GPUMemBlock<PrimMat> mPrimMemBlocks[2];
    /* 0x4d8 */ agl::VertexBuffer mPrimVertexBuffers[2];
    /* 0x718 */ agl::VertexAttribute mPrimVertexAttributes[2];
    /* 0xad8 */ agl::TextureData mTextureData;
    /* 0xc00 */ agl::TextureSampler mTextureSampler;
    /* 0xd70 */ u8 _d70[0xd84 - 0xd70];

    /// Whether the red, green, blue and alpha channels of the decal buffer are written.
    /* 0xd84 */ bool mIsEnableColorR;
    /* 0xd85 */ bool mIsEnableColorG;
    /* 0xd86 */ bool mIsEnableColorB;
    /* 0xd87 */ bool mIsEnableColorA;
    /// Non-zero when the decal is drawn as an AO decal.
    /* 0xd88 */ s32 mIsAo;
};

}  // namespace agl::fx
