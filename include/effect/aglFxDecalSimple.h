#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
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

namespace agl::fx {

/// Simple planar decals projected onto geometry.
class DecalSimple : public DecalBase, public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// One decal primitive.
    // TODO: the layout has not been decompiled yet.
    class PrimMat;

    DecalSimple();
    ~DecalSimple() override;

protected:
    // The layout is taken from the constructor and the destructor of the class; only the members
    // in the gaps left below (_438 and _d70) are still unknown.
    /* 0x1e0 */ s32 mUniformBlockNum;
    /* 0x1e8 */ agl::UniformBlock* mUniformBlocks;
    /* 0x1f0 */ u32 mFlags;
    /* 0x1f8 */ agl::utl::DebugTexturePage mDebugTexturePage;
    /* 0x438 */ u8 _438[0x468 - 0x438];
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
    /* 0xd88 */ u8 _d88[4];
};

}  // namespace agl::fx
