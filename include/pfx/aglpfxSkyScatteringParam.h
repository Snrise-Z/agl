#pragma once

#include <basis/seadTypes.h>
#include <math/seadMatrix.h>

#include "KingSystem/Utils/Types.h"

namespace agl {
class TextureData;

namespace pfx {

class Sky;

/// What the scattering pass draws with: the sky and the view it is drawn for, the matrices and the
/// depth range the sky is projected with, the amplifier of the fog the scene adds and the textures
/// the scene mixes the sky with.
struct SkyScatteringParam {
    Sky* mSky;                           // 0x00
    s32 mViewIndex;                      // 0x08
    const sead::Matrix44f* mProjMatrix;  // 0x10
    const sead::Matrix34f* mViewMatrix;  // 0x18
    f32 mNear;                           // 0x20
    f32 mFar;                            // 0x24
    f32 mAdhocAmplifier;                 // 0x28
    const TextureData* mColorTexture;    // 0x30
    const TextureData* mDepthTexture;    // 0x38
};
KSYS_CHECK_SIZE_NX150(SkyScatteringParam, 0x40);

}  // namespace pfx
}  // namespace agl
