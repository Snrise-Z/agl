#pragma once

#include <basis/seadTypes.h>
#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl::fx {

/// The radial blur post effect.
class RadialBlur {
public:
    /// One vertex of a blur pass.
    // TODO: the vertex layout has not been decompiled yet.
    struct Vertex;

    /// The parameters of one blur.
    struct BlurParameter {
        BlurParameter();

        /* 0x00 */ u32 mType;
        /* 0x04 */ u32 mGroup;
        /* 0x08 */ u32 mPriority;
        /* 0x0c */ f32 mBias;
        /* 0x10 */ f32 mAttenuation;
        /// Meaning unknown; three ones vectors and a (1, 1, 1, 0) vector.
        /* 0x14 */ sead::Vector4f mValues[4];
        /* 0x54 */ bool mIsEnable;
        /* 0x58 */ u32 mReserved;
        /* 0x5c */ bool mIsUseColor;
        /* 0x60 */ u32 mDivideNum;
        /* 0x64 */ u32 mSampleNum;
        /* 0x68 */ u32 mMode;
        /* 0x6c */ f32 mScale;
        /* 0x70 */ s32 mIteration;
    };
    KSYS_CHECK_SIZE_NX150(BlurParameter, 0x74);

    RadialBlur();
    virtual ~RadialBlur();

    void calc();

    // NOTE: the members are declared here because gsys fills the effect directly.
    /* 0x08 */ s32 mVisibilityNum;
    /* 0x10 */ u32* mVisibility;
    /* 0x18 */ s32 mNum;
    /* 0x20 */ BlurParameter* mElements;
    /* 0x28 */ u32 mFlags;
    /* 0x2c */ BlurParameter mInlineElement;
    /* 0xa0 */ s32 mUsedNum;
};

}  // namespace agl::fx
