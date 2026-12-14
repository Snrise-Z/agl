#pragma once

#include <nvn/nvn.h>
#include "common/aglResBinaryShaderProgram.h"
#include "common/aglResShaderBinary.h"
#include "common/aglResShaderProgram.h"

namespace agl {

struct ResBinaryShaderArchiveData {
    union {
        char mSignature[4];
        u32 mSigWord;
    };
    u32 mVersion;
    u32 mFileSize;
    u32 mEndian;
    u32 mResolved;
    u32 mNameLen;
    u8 _18[8];                  // 0x18
    NVNmemoryPool mMemoryPool;  // 0x20
    NVNbuffer mBuffer;          // 0x120
    // char mName[];

public:
    static u32 getVersion();
    static u32 getSignature();
    static const char* getExtension();

private:
    static const u32 cVersion = 8;
    static const u32 cSignature = 0x53484142;  // SHAB
    static const u32 cEndianCheckBit = 0x01000001;

    friend class ResCommon<ResBinaryShaderArchiveData>;
    friend class ResBinaryShaderArchive;
};
static_assert(sizeof(ResBinaryShaderArchiveData) == 0x150,
              "agl::ResBinaryShaderArchiveData size mismatch");

class ResBinaryShaderArchive : public ResCommon<ResBinaryShaderArchiveData> {
    AGL_RES_FILE_HEADER()

public:
    using ResCommon::ResCommon;

    const char* getName() const {
        const DataType* const data = ptr();
        return (const char*)(data + 1);
    }

    ResShaderBinaryArray getResShaderBinaryArray() const {
        const DataType* const data = ptr();
        return (const ResShaderBinaryArrayData*)((uintptr_t)(data + 1) + data->mNameLen);
    }

    s32 getResShaderBinaryNum() const { return getResShaderBinaryArray().getNum(); }

    ResBinaryShaderProgramArray getResBinaryShaderProgramArray() const {
        const ResShaderBinaryArrayData* const data = getResShaderBinaryArray().ptr();
        return (const ResBinaryShaderProgramArrayData*)((uintptr_t)data + data->mSize);
    }

    s32 getResBinaryShaderProgramNum() const { return getResBinaryShaderProgramArray().getNum(); }

    void cleanUp();

    bool setUp(bool le_resolve_pointers);
};

}  // namespace agl
