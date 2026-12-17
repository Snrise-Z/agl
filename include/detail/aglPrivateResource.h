#pragma once

#include <basis/seadTypes.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"

namespace sead {
class ArchiveFileDevice;
class ArchiveRes;
class Heap;
}  // namespace sead

namespace agl {
class TextureSampler;
}

namespace agl::detail {

class PrivateResource : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(PrivateResource)

    PrivateResource();
    virtual ~PrivateResource();

public:
    sead::Heap* getWorkHeap() const { return mWorkHeap; }
    sead::Heap* getShaderHeap() const { return mShaderHeap; }
    sead::Heap* getDebugHeap() const { return mDebugHeap; }

    void initialize(sead::Heap* work_heap, sead::Heap* debug_heap, u64 work_heap_size,
                    u64 debug_heap_size);
    void createArchive(sead::ArchiveRes* archive_res);

private:
    static void debugPrintFn(const sead::SafeString& str);

    sead::Heap* mWorkHeap{};
    sead::Heap* mShaderHeap{};  // 0x30, used when expanding shader source text
    u8 _38[0x58 - 0x38];
    u32 _58{};
    void* _60{};
    sead::ArchiveFileDevice* mArchiveFileDevice{};
    sead::ArchiveRes* mArchiveRes{};
    sead::Heap* mDebugHeap{};
    u8* mTextureSamplerBuffer{};
    TextureSampler* mTextureSampler{};
    GPUMemBlock<u8> mGPUMemBlock;
    void (*mDebugPrintFn)(const sead::SafeString& str) = debugPrintFn;
    // Pointer/size pairs that initialize() clears; no decompiled code reads them yet.
    struct DebugBuffer {
        void* mBuffer;  // 0x0
        u32 mSize;      // 0x8
    };
    DebugBuffer mDebugBuffers[3];  // 0xd0
};

KSYS_CHECK_SIZE_NX150(PrivateResource, 0x100);

}  // namespace agl::detail
