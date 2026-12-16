#pragma once

namespace sead {
class Heap;
}

namespace agl {

class ShaderProgramArchive;

namespace eft {

/// Sets up the shader programs used to render stars.
class Star {
public:
    static void setUpShader(ShaderProgramArchive* archive, sead::Heap* heap);
};

}  // namespace eft
}  // namespace agl
