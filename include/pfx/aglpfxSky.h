#pragma once

namespace sead {
class Heap;
}

namespace agl {

class ShaderProgramArchive;

namespace pfx {

/// Sets up the shader programs used to render the sky.
class Sky {
public:
    static void setUpShader(ShaderProgramArchive* archive, sead::Heap* heap);
};

}  // namespace pfx
}  // namespace agl
