#pragma once

#include "KingSystem/Utils/Types.h"

namespace agl {
class DrawContext;
class ShaderProgram;

namespace pfx {

class Sky;

/// The state the precompute passes keep: the sky whose parameters they upload, the context they
/// are drawn into and the program they are drawn with.
struct SkyPrecomputeState {
    Sky* mSky;                  // 0x00
    DrawContext* mDrawContext;  // 0x08
    ShaderProgram* mProgram;    // 0x10
};
KSYS_CHECK_SIZE_NX150(SkyPrecomputeState, 0x18);

}  // namespace pfx
}  // namespace agl
