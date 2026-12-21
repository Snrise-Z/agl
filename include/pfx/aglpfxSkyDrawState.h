#pragma once

#include "KingSystem/Utils/Types.h"

namespace agl {
class DrawContext;
class ShaderProgram;

namespace pfx {

/// The state the sky passes that draw into the program that was activated last keep: the context
/// they are drawn into and the program itself.
struct SkyDrawState {
    DrawContext* mDrawContext;  // 0x00
    ShaderProgram* mProgram;    // 0x08
};
KSYS_CHECK_SIZE_NX150(SkyDrawState, 0x10);

}  // namespace pfx
}  // namespace agl
