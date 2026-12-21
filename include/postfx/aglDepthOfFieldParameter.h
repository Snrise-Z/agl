#pragma once

#include <math/seadMathCalcCommon.hpp>
#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Utils/Types.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {
class TextureData;
}

namespace agl::pfx {

/// The parameters of the depth of field post effect.
class DepthOfFieldParameter {
public:
    /// The shape of one vignetting layer: its type and the (range, scale, offset) triplet that
    /// describes it.
    class VignettingShapeParam {
    public:
        void initialize(const sead::SafeString& name, utl::IParameterObj* param_obj,
                        sead::Heap* heap);

        utl::Parameter<s32> mType;              // 0x00
        utl::Parameter<sead::Vector2f> mRange;  // 0x20
        utl::Parameter<sead::Vector2f> mScale;  // 0x40
        utl::Parameter<sead::Vector2f> mTrans;  // 0x60
    };

    KSYS_CHECK_SIZE_NX150(VignettingShapeParam, 0x80);

    DepthOfFieldParameter();

    void initialize(utl::IParameterObj* param_obj, sead::Heap* heap);
    void assignShaderProgram_();

    /// Recomputes the indirect texture transform the compose pass samples with from the
    /// translation, scale and rotation parameters.
    KSYS_ALWAYS_INLINE void updateIndirectTexMtx_() {
        const f32 rotate = mIndirectTexRotate.ref();
        const f32 sin_rotate = sead::Mathf::sin(rotate);
        const f32 cos_rotate = sead::Mathf::cos(rotate);
        const sead::Vector2f scale = mIndirectTexScale.ref();
        const sead::Vector2f trans = mIndirectTexTrans.ref();

        mIndirectTexMtx0.x = cos_rotate * scale.x;
        mIndirectTexMtx0.y = -sin_rotate * scale.y;
        mIndirectTexMtx0.z = cos_rotate * scale.x * trans.x - sin_rotate * scale.y * trans.y;
        mIndirectTexMtx0.w = 0.0f;

        mIndirectTexMtx1.x = sin_rotate * scale.x;
        mIndirectTexMtx1.y = cos_rotate * scale.y;
        mIndirectTexMtx1.z = sin_rotate * scale.x * trans.x + cos_rotate * scale.y * trans.y;
        mIndirectTexMtx1.w = 0.0f;
    }

    utl::Parameter<bool> mEnableNear;                  // 0x000
    utl::Parameter<bool> mEnableFar;                   // 0x020
    utl::Parameter<bool> mDepthBlur;                   // 0x040
    utl::Parameter<bool> mEnableVignettingColor;       // 0x060
    utl::Parameter<bool> mEnableVignettingBlur;        // 0x080
    utl::Parameter<bool> mEnableVignetting2Shape;      // 0x0a0
    utl::Parameter<bool> mEnableColorControl;          // 0x0c0
    utl::Parameter<bool> mEnableColorReverse;          // 0x0e0
    utl::Parameter<bool> mIndirectEnable;              // 0x100
    utl::Parameter<bool> mIndirectDepthCancelEnable;   // 0x120
    utl::Parameter<bool> mEnableReduceDraw;            // 0x140
    utl::Parameter<bool> mEnableDofFarMax;             // 0x160
    utl::Parameter<bool> mEnableIndirectFromFull;      // 0x180
    utl::Parameter<f32> mStart;                        // 0x1a0
    utl::Parameter<f32> mEnd;                          // 0x1c0
    utl::Parameter<f32> mFarStart;                     // 0x1e0
    utl::Parameter<f32> mFarEnd;                       // 0x200
    utl::Parameter<f32> mLevel;                        // 0x220
    utl::Parameter<f32> mDepthBlurAdd;                 // 0x240
    utl::Parameter<f32> mDofFarMax;                    // 0x260
    utl::Parameter<f32> mSaturateMin;                  // 0x280
    utl::Parameter<sead::Vector4f> mColorCtrlDepth;    // 0x2a0
    utl::Parameter<sead::Vector2f> mIndirectTexTrans;  // 0x2c8
    utl::Parameter<sead::Vector2f> mIndirectTexScale;  // 0x2e8
    utl::Parameter<f32> mIndirectTexRotate;            // 0x308
    utl::Parameter<f32> mIndirectScale;                // 0x328
    utl::Parameter<f32> mVignettingBlur;               // 0x348
    utl::Parameter<s32> mVignettingBlend;              // 0x368
    utl::Parameter<sead::Color4f> mVignettingColor;    // 0x388
    VignettingShapeParam mVignettingShape0;            // 0x3b0
    VignettingShapeParam mVignettingShape1;            // 0x430
    utl::Parameter<sead::Color4f> mFarMulColor;        // 0x4b0
    u8 _4d8[0x528 - 0x4d8];                            // 0x4d8
    u8 _528[0x538 - 0x528];                            // 0x528
    /// The base scale of the blur mipmap texture DepthOfField::allocBuffer allocates.
    f32 mBlurMipMapScale;    // 0x538
    f32 mBlurMipMapScaleX;   // 0x53c
    f32 mBlurMipMapScaleY;   // 0x540
    u8 _544[0x548 - 0x544];  // 0x544
    /// The indirect texture of this context, set by DepthOfField::setIndirectTextureData.
    const TextureData* mIndirectTextureData;  // 0x548
    u8 _550[0x560 - 0x550];                   // 0x550
    /// The two rows of the indirect texture transform the compose pass samples with. They are
    /// recomputed from mIndirectTexTrans, mIndirectTexScale and mIndirectTexRotate.
    sead::Vector4f mIndirectTexMtx0;  // 0x560
    sead::Vector4f mIndirectTexMtx1;  // 0x570
    u8 _580[0x588 - 0x580];           // 0x580
};

KSYS_CHECK_SIZE_NX150(DepthOfFieldParameter, 0x588);

}  // namespace agl::pfx
