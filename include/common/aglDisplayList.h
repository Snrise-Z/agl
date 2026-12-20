#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include <prim/seadBitFlag.h>
#include "common/aglGPUMemAddr.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class ExecuteDisplayList;

namespace lyr {
class RenderDisplay;
}  // namespace lyr

class DisplayList {
    friend class DrawContext;
    friend class lyr::RenderDisplay;

public:
    DisplayList();
    virtual ~DisplayList();

    void setControlMemory(void* memory, u64 size);
    void clear();
    void setBuffer(GPUMemAddr<u8> buffer, u64 size);
    void setValidSize(u64 size);
    void copyTo(DisplayList* other) const;
    void copyTo(ExecuteDisplayList* other) const;
    bool beginDisplayList();
    u32 endDisplayList();
    bool beginDisplayListBuffer(GPUMemAddr<u8> addr, u64 size, bool invalidate_cpu);
    void endDisplayListBuffer(sead::Heap* heap);
    void adjustValueSize();
    void invalidateCPUCache() const;
    void dump() const;
    void callDirect(DrawContext* context) const;
    void setDisplayName(const char* name) { mDisplayName = name; }
    GPUMemAddr<u8> getBuffer() const { return mBuffer; }
    u32 getUsedSize() const { return mUsedSize; }
    const NVNcommandHandle& getCommandHandle() const { return mCommandHandle; }
    bool isValid() const { return mFlag.isOn(Flag::cFlagValid); }
    static void* suspend(void** out);
    static void resume(void* state, u64 size);
    u64 calcRemainingSize();

    static void outOfMemoryCallback_(NVNcommandBuffer* cmd_buf, NVNcommandBufferMemoryEvent event,
                                     size_t size, void* data);

private:
    static const u32 cControlMemorySize = 0x200;

    enum Flag : u8 {
        cFlagValid = 1 << 0,                  // the list holds recorded commands
        cFlagRecorded = 1 << 1,               // recording has finished
        cFlagRecording = 1 << 3,              // recording is in progress
        cFlagControlMemoryExternal = 1 << 4,  // the control memory is not the default buffer
    };

    GPUMemAddr<u8> mBuffer;                     // 0x08
    u32 mBufferSize;                            // 0x20
    sead::BitFlag<u8> mFlag;                    // 0x24
    u32 mUsedSize;                              // 0x28
    alignas(8) u8 mControlMemoryBuffer[0x208];  // 0x30: default control memory (0x200 used)
    u32 mControlMemorySize;                     // 0x238
    u32 mControlMemoryUsed;                     // 0x23c
    void* mControlMemory;                       // 0x240
    NVNcommandHandle mCommandHandle;            // 0x248
    NVNcommandBuffer* mCommandBuffer;           // 0x250
    const char* mDisplayName;                   // 0x258
};

static_assert(sizeof(DisplayList) == 0x260);

}  // namespace agl
