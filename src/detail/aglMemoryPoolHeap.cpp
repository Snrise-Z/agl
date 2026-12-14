#include "detail/aglMemoryPoolHeap.h"

#include <heap/seadHeap.h>
#include "common/aglGPUMemBlock.h"

namespace agl::detail {

void MemoryPoolHeap::pushBack(GPUMemBlockBase* block) {
    if (mpHead != nullptr)
        mpHead->addList(block);
    else
        mpHead = block;
}

// NON_MATCHING: identical logic; the list traversal evaluates the tail pointer at a different point
// and the heap free call is scheduled differently, which changes register allocation.
void MemoryPoolHeap::freeToHeap(GPUMemBlockBase* block) {
    sead::CriticalSection* criticalSection = nullptr;
    if (mpManager->getHeap()->isLockEnabled()) {
        criticalSection = &mpManager->mCS;
        criticalSection->lock();
    }

    GPUMemBlockBase* node = mpHead;
    if (node != nullptr) {
        GPUMemBlockBase* prev = nullptr;
        while (node != block) {
            prev = node;
            node = node->mpTail;
            if (node == nullptr)
                break;
        }
        if (node != nullptr) {
            if (prev == nullptr)
                mpHead = node->mpTail;
            else
                prev->mpTail = node->mpTail;
        }
    }

    mMemoryHeap->free(reinterpret_cast<void*>(block->getByteOffset() + cMemoryPoolHeapBaseOffset));
    if (mMemoryHeap->isEmpty())
        mpManager->freeMemoryPoolHeap(this);

    if (criticalSection != nullptr)
        criticalSection->unlock();
}

}  // namespace agl::detail
