#pragma once

#include <container/seadBuffer.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "common/aglGPUMemAddr.h"
#include "common/aglResBinaryShaderArchive.h"
#include "common/aglResShaderArchive.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderProgramArchiveListener.h"

namespace agl {

class ResShaderProgram;
class ResShaderSource;
class ShaderProgram;
class ShaderProgramEdit;
class ShaderSource;

class ShaderProgramArchive : public sead::IDisposer, public sead::hostio::Node {
public:
    ShaderProgramArchive();
    virtual ~ShaderProgramArchive();

    void destroy();
    void createWithOption(ResBinaryShaderArchive, ResShaderArchive, u32, sead::Heap*);
    void setResShaderArchive_(ResShaderArchive, sead::Heap*);
    void destroyResFile_();
    void initialize(ShaderProgramArchive*, s32, ResShaderProgram, sead::Heap*);
    void updateCompileInfo();
    void setUp();
    bool setUp_(bool);
    void setUpFromObjectReflector(bool, bool);
    int searchShaderProgramIndex(const sead::SafeString&) const;

    bool isValid() const { return mBinaryShaderArchive.isValid() || mResShaderArchive.isValid(); }

    ShaderProgram* getShaderProgram(s32 index) {
        if (index >= 0 && static_cast<u32>(index) < static_cast<u32>(mShaderPrograms.size()))
            return &mShaderPrograms[index];
        return nullptr;
    }

    sead::FormatFixedSafeString<1024> genMessage(sead::hostio::Context* context);
    void listenPropertyEvent(const sead::hostio::PropertyEvent* property_event);

private:
    friend class ShaderProgramEdit;
    friend class ShaderSource;

    ResBinaryShaderArchive mBinaryShaderArchive;          // 0x28
    ResShaderArchive mResShaderArchive;                   // 0x30
    sead::Buffer<ShaderProgram> mShaderPrograms;          // 0x38
    ShaderProgramEdit* mShaderProgramEdit = nullptr;      // 0x48
    ShaderProgramArchiveListener* mListener = nullptr;    // 0x50
    u32 mVariationNum = 0;                                // 0x58
    GPUMemAddrBase mNVNbufferAddr;                        // 0x60
    u16 mSetUpCounter = 0;                                // 0x78
    u16 mFlags = 0;                                       // 0x7a
    sead::Buffer<ShaderProgramEdit> mShaderProgramEdits;  // 0x80
    sead::Buffer<ShaderSource> mShaderSources;            // 0x90
    sead::Buffer<const char*> mShaderSourceTexts;         // 0xa0
    sead::Buffer<const char*> mShaderSourceNames;         // 0xb0
};
static_assert(sizeof(ShaderProgramArchive) == 0xC0);

}  // namespace agl
