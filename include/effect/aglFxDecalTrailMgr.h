#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglRenderTarget.h"
#include "detail/aglUniformBlock.h"
#include "effect/aglFxDecalDrawer.h"
#include "effect/aglFxDecalTrail.h"
#include "utility/aglParameterIO.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class TextureSampler;

namespace fx {

/// Manages the decal trails of one model scene.
class DecalTrailMgr : public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// Bits of mFlags that are mirrored to every trail.
    enum Flag {
        Flag_Enable = 1 << 0,
        Flag_Mirror1 = 1 << 1,
        Flag_Mirror2 = 1 << 2,
        Flag_CopyParam1 = 1 << 3,
        Flag_CopyParam0 = 1 << 27,
        Flag_Mirror3 = 1 << 28,
        Flag_Mirror4 = 1 << 29,
        Flag_Mirror5 = 1 << 30,
    };

    DecalTrailMgr();
    ~DecalTrailMgr() override;

    void initialize(s32 maxBlockNum, s32 maxTrailNum, sead::Heap* heap);
    void calc();
    void calcGPU(s32 index, const sead::Matrix34f& mtx34, const sead::Matrix44f& mtx44, f32 a,
                 f32 b, f32 c, f32 d) const;
    virtual void draw(DrawContext* drawContext, s32 index, const RenderTargetDepth& depth,
                      const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const;

    /// Returns whether the given bit of mFlags is set.
    bool hasFlag(Flag flag) const { return (mFlags & flag) != 0; }

    /// The trails that passed the visibility test in calc().
    const sead::PtrArray<DecalTrail>& getVisibleTrails() const { return mVisibleTrails; }

private:
    UniformBlock& getUniformBlock(s32 index) const {
        const s32 clamped =
            static_cast<u32>(index) < static_cast<u32>(mUniformBlockNum) ? index : 0;
        return mUniformBlocks[clamped];
    }

    /* 0x1d8 */ s32 mUniformBlockNum;
    /* 0x1e0 */ UniformBlock* mUniformBlocks;
    /* 0x1e8 */ s32 mViewIndex;
    /* 0x1ec */ u32 mFlags;
    /* 0x1f0 */ s32 mMaxTrailNum;
    /* 0x1f4 */ sead::Vector4f mParam0;
    /* 0x204 */ sead::Vector2f mParam1;
    /* 0x20c */ f32 mParam2;
    /* 0x210 */ s32 mMaxUniformBlockNum;
    /* 0x218 */ sead::PtrArray<DecalTrail> mTrails;
    /* 0x228 */ sead::PtrArray<DecalTrail> mVisibleTrails;
    /* 0x238 */ sead::Vector4f mParam3;
};

KSYS_CHECK_SIZE_NX150(DecalTrailMgr, 0x248);

}  // namespace fx
}  // namespace agl
