#pragma once

#include <basis/seadTypes.h>

namespace nn::gfx {
class ResTexture;
}

namespace nn::g3d {
class MaterialAnimObj;
}

namespace agl::g3d {

/// Provides access to the texture slots of a g3d runtime material animation
/// object.
class MaterialAnimObj {
public:
    static void SetResTexture(nn::g3d::MaterialAnimObj*, s32 index, nn::gfx::ResTexture*);
};

}  // namespace agl::g3d
