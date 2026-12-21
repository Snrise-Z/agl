#pragma once

#include <math/seadVector.h>

#include "KingSystem/Utils/Types.h"

namespace agl::pfx {

/// The sizes the sky shaders read the lookup tables with, named after the uniform each entry is
/// uploaded to. The first two components are the size and the last two its reciprocals.
struct SkyLutSize {
    sead::Vector4f mSizeTransmittance;            // 0x00
    sead::Vector4f mSizeIrradiance;               // 0x10
    sead::Vector4f mSizeBakedInscatter;           // 0x20
    sead::Vector4f mSizeBakedRangeTransmittance;  // 0x30
    sead::Vector4f mSizeAltitude;                 // 0x40
    sead::Vector4f mSizeSunZenithAngle;           // 0x50
    sead::Vector4f mSizeViewZenithAngle;          // 0x60
    sead::Vector4f mSizeSunViewAngle;             // 0x70
};
KSYS_CHECK_SIZE_NX150(SkyLutSize, 0x80);

}  // namespace agl::pfx
