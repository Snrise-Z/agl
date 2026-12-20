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

/// Simple planar decals projected onto geometry: every decal primitive is drawn by instancing the
/// cube of PrimitiveShape with its transform and its color.
class DecalSimple : public DecalBase, public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// Bits of mFlags.
    enum Flag : u32 {
        /// Set by the constructor; no decompiled function reads it yet.
        Flag_Enable = 1 << 0,
        /// Draws the decal primitives with depth testing and depth writing.
        Flag_DepthTestWrite = 1 << 27,
        /// Draws the decal primitives without depth testing or depth writing.
        Flag_NoDepthTestWrite = 1 << 28,
        /// Draws the decal primitives with a less-or-equal depth test and back face culling.
        Flag_DepthTestLEqual = 1 << 29,
    };

    /// The instance data of one decal primitive: it is drawn as one instance of the cube of
    /// PrimitiveShape and the six vectors below are the instance streams of the cube.
    class PrimMat {
    public:
        /// The columns of the transform of the cube, in the order the vertex shader reads them.
        sead::Vector4f mCol[4];  // 0x00
        /// The color of the decal primitive.
        sead::Color4f mColor;  // 0x40
        /// The slice of the decal texture the primitive reads and the alpha it is faded with.
        sead::Vector4f mTextureParam;  // 0x50
    };
    KSYS_CHECK_SIZE_NX150(PrimMat, 0x60);

    /// The projection parameters of one decal primitive: the uniform block the decal shader reads
    /// the decal matrix and the projection matrix from.
    class Context {
    public:
        agl::UniformBlock mUniformBlock;  // 0x00
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x78);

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
    void drawPrim(DrawContext* draw_context, s32 index, const Context& context,
                  const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const;

    /// The sampler the decal reads its texture from.
    agl::TextureSampler& getTextureSampler() { return mTextureSampler; }

    /// Selects whether the decal is drawn as an AO decal.
    void setIsAo(s32 is_ao) { mIsAo = is_ao; }

protected:
    /// The projection parameters of the decal primitive with the given index; an index out of
    /// range falls back to the first primitive.
    Context& getContext(s32 index) const {
        if (static_cast<u32>(index) < static_cast<u32>(mUniformBlockNum))
            return mUniformBlocks[index];
        return mUniformBlocks[0];
    }

    /* 0x1e0 */ s32 mUniformBlockNum;
    /* 0x1e8 */ Context* mUniformBlocks;
    /* 0x1f0 */ u32 mFlags;
    /* 0x1f8 */ agl::utl::DebugTexturePage mDebugTexturePage;
    /// The default placement and alpha of a decal primitive. No decompiled function reads them
    /// yet.
    /* 0x438 */ sead::Vector3f mDefaultPos;
    /* 0x444 */ sead::Vector3f mDefaultAngle;
    /* 0x450 */ sead::Vector3f mDefaultSize;
    /* 0x45c */ f32 mDefaultAlpha;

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

    /// The number of decal primitives the decal draws; saturates at the capacity of a buffer.
    /* 0xd70 */ s32 mPrimNum;
    /// The slot of the primitive buffer the next primitive is written to.
    /* 0xd74 */ s32 mPrimIndex;
    /// The number of primitive buffers the decal uses; two for AO decals, one otherwise.
    /* 0xd78 */ s32 mBufferNum;
    /// The primitive buffer view the decal is written to and drawn from.
    /* 0xd7c */ s32 mViewIndex;
    /// The primitive buffer view the decal had before calc() switched it.
    /* 0xd80 */ s32 mPrevViewIndex;

    /// Whether the red, green, blue and alpha channels of the decal buffer are written.
    /* 0xd84 */ bool mIsEnableColorR;
    /* 0xd85 */ bool mIsEnableColorG;
    /* 0xd86 */ bool mIsEnableColorB;
    /* 0xd87 */ bool mIsEnableColorA;
    /// Non-zero when the decal is drawn as an AO decal.
    /* 0xd88 */ s32 mIsAo;
};
KSYS_CHECK_SIZE_NX150(DecalSimple, 0xd90);

}  // namespace agl::fx
