#pragma once

namespace nn::gfx {
class ResTexture;
}

namespace agl::g3d {

/// Initializes or finalizes the gfx resources of a g3d texture resource.
class ResTexture {
public:
    static void Initialize(nn::gfx::ResTexture*);
    static void Finalize(nn::gfx::ResTexture*);
};

}  // namespace agl::g3d
