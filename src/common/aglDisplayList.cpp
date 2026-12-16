#include "common/aglDisplayList.h"

#include <cstring>
#include <basis/seadNew.h>
#include <gfx/nin/seadGraphicsNvn.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadPtrUtil.h>
#include <thread/seadThread.h>
#include <time/seadTickSpan.h>
#include "common/aglExecuteDisplayList.h"
#include "common/aglGPUCommon.hpp"
#include "common/aglGPUMemBlock.h"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl {

// NON_MATCHING: identical logic; the adjacent zero initialisations of the buffer size and the flag
// are merged into a wider store and the independent stores are scheduled differently.
DisplayList::DisplayList()
    : mBuffer(), mBufferSize(0), mFlag(), mUsedSize(0), mControlMemorySize(cControlMemorySize),
      mControlMemoryUsed(0), mControlMemory(sead::PtrUtil::align(mControlMemoryBuffer, 8)),
      mCommandBuffer(nullptr), mDisplayName("untitled") {}

// NON_MATCHING: identical logic and instructions; only the register allocation and the scheduling
// of the independent stores differ because clear() is inlined.
DisplayList::~DisplayList() {
    clear();
}

void DisplayList::setControlMemory(void* memory, u64 size) {
    if (memory != nullptr) {
        mFlag.set(Flag::cFlagControlMemoryExternal);
    } else {
        mFlag.reset(Flag::cFlagControlMemoryExternal);
        memory = sead::PtrUtil::align(mControlMemoryBuffer, 8);
        size = cControlMemorySize;
    }

    mControlMemory = memory;
    mControlMemorySize = size;
    mControlMemoryUsed = 0;
}

// NON_MATCHING: identical logic and instructions; only the register allocation and the scheduling
// of the independent stores differ.
void DisplayList::clear() {
    // The valid bit mirrors whether the control memory still holds recorded commands.
    mFlag.setDirect(
        static_cast<u8>((mFlag.getDirect() & ~(Flag::cFlagValid | Flag::cFlagRecorded)) |
                        (mControlMemoryUsed != 0 ? Flag::cFlagValid : 0)));

    mBufferSize = 0;
    mBuffer.mMemoryPool = nullptr;
    mBuffer.mAlignmentAddr = 0;
    mBuffer.mMemoryBlock = nullptr;
    mUsedSize = 0;
}

void DisplayList::setBuffer(GPUMemAddr<u8> buffer, u64 size) {
    mBufferSize = buffer.isValid() ? static_cast<u32>(size) : 0;
    mBuffer = buffer;

    mFlag.reset(Flag::cFlagRecorded);
    if (mControlMemoryUsed == 0)
        mFlag.reset(Flag::cFlagValid);
    else
        mFlag.set(Flag::cFlagValid);
    mUsedSize = 0;
}

void DisplayList::copyTo(DisplayList* other) const {
    other->mBuffer = mBuffer;
    other->mBufferSize = mBufferSize;
    other->mFlag.change(Flag::cFlagValid, mFlag.isOn(Flag::cFlagValid));
    other->mFlag.change(Flag::cFlagRecorded, mFlag.isOn(Flag::cFlagRecorded));
    other->mUsedSize = mUsedSize;
    other->mCommandHandle = mCommandHandle;
}

void DisplayList::copyTo(ExecuteDisplayList* other) const {
    if (!mFlag.isOn(Flag::cFlagValid)) {
        other->mFlag.makeAllZero();
        other->mCommandHandle = 0;
        return;
    }

    other->mFlag.set(ExecuteDisplayList::Flag::isRecorded);
    other->mFlag.change(ExecuteDisplayList::Flag::isValid, mFlag.isOn(Flag::cFlagRecorded));
    other->mCommandHandle = mCommandHandle;
}

bool DisplayList::beginDisplayList() {
    if (mControlMemoryUsed == 0)
        mFlag.reset(Flag::cFlagValid);
    else
        mFlag.set(Flag::cFlagValid);
    mUsedSize = 0;

    NVNdevice* device = driver::GraphicsDriverMgr::instance()->getNVNDevice();
    nvnCommandBufferInitialize(mCommandBuffer, device);
    nvnCommandBufferSetMemoryCallback(mCommandBuffer, outOfMemoryCallback_);
    nvnCommandBufferSetMemoryCallbackData(mCommandBuffer, this);
    nvnCommandBufferAddControlMemory(mCommandBuffer, mControlMemory, mControlMemorySize);
    nvnCommandBufferAddCommandMemory(
        mCommandBuffer, reinterpret_cast<const NVNmemoryPool*>(mBuffer.mMemoryPool),
        static_cast<ptrdiff_t>(static_cast<u32>(mBuffer.mAlignmentAddr)),
        sead::Mathu::max(mBufferSize, cControlMemorySize));
    nvnCommandBufferBeginRecording(mCommandBuffer);

    mFlag.set(Flag::cFlagRecording);
    return true;
}

// NON_MATCHING: identical logic and instructions; only the position of the final flag store
// differs.
u32 DisplayList::endDisplayList() {
    mCommandHandle = nvnCommandBufferEndRecording(mCommandBuffer);
    mControlMemoryUsed = nvnCommandBufferGetControlMemoryUsed(mCommandBuffer);

    u64 command_memory_used = nvnCommandBufferGetCommandMemoryUsed(mCommandBuffer);
    if (command_memory_used != 0 || mControlMemoryUsed != 0)
        mFlag.set(Flag::cFlagValid);
    else
        mFlag.reset(Flag::cFlagValid);
    mUsedSize = command_memory_used;

    nvnCommandBufferFinalize(mCommandBuffer);
    mFlag.reset(Flag::cFlagRecording);
    mFlag.set(Flag::cFlagRecorded);
    mCommandBuffer = nullptr;

    return mUsedSize;
}

// NON_MATCHING: identical logic; the buffer's memory pool pointer is loaded a second time because
// the compiler cannot prove that the member stores do not alias the by-value parameter, and the
// register allocation differs.
bool DisplayList::beginDisplayListBuffer(GPUMemAddr<u8> addr, u64 size, bool invalidate_cpu) {
    if (invalidate_cpu)
        addr.invalidateCPUCache(size);

    const bool valid = addr.isValid();
    mBuffer.mAlignmentAddr = addr.mAlignmentAddr;
    mBuffer.mMemoryPool = addr.mMemoryPool;
    mBufferSize = valid ? static_cast<u32>(size) : 0;
    mFlag.setDirect(
        static_cast<u8>((mFlag.getDirect() & ~(Flag::cFlagValid | Flag::cFlagRecorded)) |
                        (mControlMemoryUsed != 0 ? Flag::cFlagValid : 0)));
    mBuffer.mMemoryBlock = addr.mMemoryBlock;
    mUsedSize = 0;

    NVNdevice* device = driver::GraphicsDriverMgr::instance()->getNVNDevice();
    nvnCommandBufferInitialize(mCommandBuffer, device);
    nvnCommandBufferSetMemoryCallback(mCommandBuffer, outOfMemoryCallback_);
    nvnCommandBufferSetMemoryCallbackData(mCommandBuffer, this);
    nvnCommandBufferAddControlMemory(mCommandBuffer, mControlMemory, mControlMemorySize);
    nvnCommandBufferAddCommandMemory(
        mCommandBuffer, reinterpret_cast<const NVNmemoryPool*>(mBuffer.mMemoryPool),
        static_cast<ptrdiff_t>(static_cast<u32>(mBuffer.mAlignmentAddr)),
        sead::Mathu::max(mBufferSize, cControlMemorySize));
    nvnCommandBufferBeginRecording(mCommandBuffer);

    mFlag.set(Flag::cFlagRecording);
    return true;
}

// NON_MATCHING: identical logic; the stack slots chosen for the two local GPU addresses, the
// register allocation and the instruction scheduling differ.
void DisplayList::endDisplayListBuffer(sead::Heap* heap) {
    GPUMemAddrBase addr;

    u32 size = endDisplayList();

    if (size == 0) {
        if (mControlMemoryUsed != 0) {
            mFlag.set(Flag::cFlagValid);
            mFlag.set(Flag::cFlagRecorded);
        } else {
            mFlag.reset(Flag::cFlagValid);
            mFlag.reset(Flag::cFlagRecorded);
            mFlag.reset(Flag::cFlagRecording);
        }
        mUsedSize = 0;
    } else {
        mFlag.set(Flag::cFlagValid);
        mFlag.set(Flag::cFlagRecorded);

        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(size, heap, 4, MemoryAttribute::CommandMemory);
        addr = GPUMemAddrBase(*block, 0);

        memcpy(addr.getAlignmentAddress(), mBuffer.getAlignmentAddress(), size);
        addr.flushCPUCache(size);

        // Invalidate the CPU cache for the source range that was just copied.
        GPUMemAddr<u8> src = mBuffer;
        src.invalidateCPUCache(
            reinterpret_cast<u64>(sead::PtrUtil::align(src.getAlignmentAddress() + size, 0x40)) -
            reinterpret_cast<u64>(src.getAlignmentAddress()));
    }

    mBuffer.mAlignmentAddr = addr.mAlignmentAddr;
    mBuffer.mMemoryPool = addr.mMemoryPool;
    mBuffer.mMemoryBlock = addr.mMemoryBlock;
    mBufferSize = addr.isValid() ? size : 0;
    mFlag.change(Flag::cFlagValid, mControlMemoryUsed != 0 || size != 0);
    mFlag.reset(Flag::cFlagRecorded);
    mUsedSize = size;
}

void DisplayList::dump() const {
    if (mBuffer.isValid()) {
        mBuffer.getAlignmentAddress();

        sead::TickSpan span = sead::TickSpan::makeFromMilliSeconds(2);
        for (u32 i = 0; i < (static_cast<u64>(mUsedSize) >> 2) + 4; ++i)
            sead::Thread::sleep(span);
    }
}

// The commands are submitted to the graphics queue right away, so the draw context is not needed.
void DisplayList::callDirect(DrawContext*) const {
    NVNqueue* queue = driver::GraphicsDriverMgr::instance()->getNVNQueue();
    sead::CriticalSection& criticalSection = *sead::GraphicsNvn::instance()->getCriticalSection1();

    criticalSection.lock();
    nvnQueueSubmitCommands(queue, 1, &mCommandHandle);
    nvnQueueFlush(queue);
    criticalSection.unlock();
}

void* DisplayList::suspend(void** out) {
    *out = nullptr;
    return nullptr;
}

void DisplayList::resume(void* state, u64 size) {}

u64 DisplayList::calcRemainingSize() {
    return 0;
}

void DisplayList::outOfMemoryCallback_(NVNcommandBuffer* cmd_buf, NVNcommandBufferMemoryEvent event,
                                       size_t size, void* data) {}

}  // namespace agl
