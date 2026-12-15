#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>

#include "common/aglShaderCompileInfo.h"

namespace sead {
class Heap;
}

namespace agl {

class ResShaderProgram;
class ShaderProgram;
class ShaderProgramArchive;

// Editable copy of a shader program; keeps the compile information for each shader stage so a
// program can be recompiled after its source text was modified.
class ShaderProgramEdit : public sead::hostio::Node {
public:
    ShaderProgramEdit() = default;
    virtual ~ShaderProgramEdit() { mMacroIndices.freeBuffer(); }

    void initialize(ShaderProgramArchive*, s32, ResShaderProgram, sead::Heap*);
    void updateRawText();

    // Called once a ShaderProgram has finished (re)validating its shaders.
    virtual void update(ShaderProgram*);

    friend class ShaderProgramArchive;

private:
    u16 mProgramIndex = 0;                     // 0x08
    u16 mVariationIndex = 0;                   // 0x0a
    ShaderProgramArchive* mArchive = nullptr;  // 0x10
    ShaderCompileInfo mShaderCompileInfos[4];  // 0x18
    sead::Buffer<u32> mMacroIndices;           // 0x1d8
    u8 mFlags = 0;                             // 0x1e8
};
#ifdef SWITCH
static_assert(sizeof(ShaderProgramEdit) == 0x1f0, "agl::ShaderProgramEdit size mismatch");
#endif

}  // namespace agl
