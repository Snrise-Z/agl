#pragma once

namespace agl {

class ShaderProgramArchive;

// Receives a notification once an archive has finished setting itself up.
class ShaderProgramArchiveListener {
public:
    virtual void onSetUp(ShaderProgramArchive* archive) = 0;
};

}  // namespace agl
