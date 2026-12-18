#pragma once

#include <basis/seadTypes.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "detail/aglUniformBlock.h"
#include "effect/aglFxDecalBase.h"
#include "utility/aglParameterIO.h"

namespace agl::fx {

/// One decal trail. Only the fields DecalTrailMgr touches are modelled here; the class itself is
/// decompiled by a separate task.
class DecalTrail : public DecalBase, public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    void calc();

    // Bits of mFlags that DecalTrailMgr mirrors from its own flags.
    enum Flag {
        Flag_4 = 1 << 2,
        Flag_8 = 1 << 3,
        Flag_0x10 = 1 << 4,
        /// Toggles mViewIndex on every calc(), which double buffers the uniform block.
        Flag_FlipView = 1 << 5,
        Flag_0x2000000 = 1 << 25,
        Flag_0x4000000 = 1 << 26,
        Flag_0x8000000 = 1 << 27,
    };

    /* 0x1e0 */ u8 _1e0[0x10];
    /* 0x1f0 */ u32 mFlags;
    /* 0x1f8 */ agl::UniformBlock mUniformBlock;
    /* 0x270 */ sead::Vector4f mParam0;
    /* 0x280 */ sead::Vector4f mParam1;
    /* 0x290 */ sead::Vector4f mParam2;

    // The trail keeps its points in a vertex buffer that the shader reads with the offsets
    // calc() packs into mParam2. Only calc() is decompiled, so the meaning of the single values
    // is derived from that packing.
    /// The number of points the trail consists of; cleared by calc().
    /* 0x2a0 */ u32 mNumPoints;
    /// Set to request that calc() switches the buffer the trail writes to.
    /* 0x2a4 */ bool mIsBufferSwitchRequested;
    /* 0x2a8 */ s32 mBufferIndex;
    /* 0x2ac */ s32 mHeadIndex;
    /* 0x2b0 */ s32 mTailIndex;
    /* 0x2b4 */ s32 mNumSegments;
    /* 0x2b8 */ s32 mNumWrappedSegments;
    /* 0x2bc */ s32 mVertexStride;
    u8 _2c0[0x14cc - 0x2c0];  // 0x2c0

    /// The view of mUniformBlock; Flag_FlipView toggles it on every calc().
    /* 0x14cc */ s32 mViewIndex;
    /// The view mUniformBlock had before Flag_FlipView toggled it.
    /* 0x14d0 */ s32 mPrevViewIndex;
};

}  // namespace agl::fx
