#pragma once

#include <container/seadBuffer.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>

namespace sead {
class Heap;
}

namespace agl {

class ShaderProgramArchive;
class ResShaderSource;

// A single shader source (the text of one shader stage) belonging to a ShaderProgramArchive.
class ShaderSource : public sead::IDisposer, public sead::hostio::Node {
public:
    ShaderSource() = default;
    virtual ~ShaderSource() {
        if (mRawText) {
            delete mRawText;
            mRawText = nullptr;
        }
        if (mPreprocessed) {
            delete mPreprocessed;
            mPreprocessed = nullptr;
        }
        mBuffer.freeBuffer();
    }

    void initialize(ShaderProgramArchive*, s32, ResShaderSource, bool, sead::Heap*);
    void expand();

    friend class ShaderProgramArchive;
    friend class ShaderProgramEdit;

private:
    s32 mIndex;                                     // 0x28
    u32 mFlags = 1;                                 // 0x2c
    ShaderProgramArchive* mArchive = nullptr;       // 0x30
    const void* mResShaderSource = nullptr;         // 0x38
    sead::HeapSafeString* mPreprocessed = nullptr;  // 0x40
    sead::HeapSafeString* mRawText = nullptr;       // 0x48
    sead::Buffer<u8> mBuffer;                       // 0x50
};
#ifdef SWITCH
static_assert(sizeof(ShaderSource) == 0x60, "agl::ShaderSource size mismatch");
#endif

}  // namespace agl
