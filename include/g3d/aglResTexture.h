#pragma once

namespace nn::gfx {
class ResTexture;
}

namespace agl::g3d {

/// Initializes or finalizes the gfx resources of a g3d texture resource.
/// The definitions live in aglNW4FToNN.cpp, next to agl::g3d::ResFile::Setup/Cleanup, because the
/// original inlines them there; the out-of-line copies are emitted by the same translation unit.
class ResTexture {
public:
    static void Initialize(nn::gfx::ResTexture*);
    static void Finalize(nn::gfx::ResTexture*);
};

}  // namespace agl::g3d
