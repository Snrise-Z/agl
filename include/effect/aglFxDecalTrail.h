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
};

}  // namespace agl::fx
