#include "detail/aglGPUMemBlockMgr.h"

#include <nn/os/os_TickTypes.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <gfx/nin/seadGraphicsNvn.h>
#include <heap/seadHeap.h>
#include <heap/seadSeparateHeap.h>
#include "detail/aglMemoryPoolHeap.h"
#include "detail/aglMemoryPoolVirtualMappingRequest.h"
#include "driver/aglNVNMgr.h"

namespace agl::detail {

namespace {

// Memory pool heaps track their allocations in blocks of this size.
constexpr u64 cMemoryPoolBlockSize = 0x200;

}  // namespace

const MemoryPoolType MemoryPoolType::cInvalidPoolType(0);
const MemoryPoolType MemoryPoolType::cValidPoolType(VALID_POOL_TYPE_VALUE);

SEAD_SINGLETON_DISPOSER_IMPL(GPUMemBlockMgr)

GPUMemBlockMgr::GPUMemBlockMgr() {
    mMinBlockSize = cGPUPhysicalMemorySizeAlignment;
    mFlags = GPUMemBlockMgrFlags::EnablePoolSharing;
}

GPUMemBlockMgr::~GPUMemBlockMgr() {
    mMngrHeaps.freeBuffer();
}

void GPUMemBlockMgr::initialize(sead::Heap* heap1, sead::Heap* heap2) {
    mMngrHeaps.allocBuffer(0x1000, heap1);
    mMngrHeaps.clear();
}

void GPUMemBlockMgr::enableSharedMemoryPool(bool enabled) {
    mFlags.change(GPUMemBlockMgrFlags::EnablePoolSharing, enabled);
}

u64 GPUMemBlockMgr::calcGPUMemorySize(u64 userSize) {
    return sead::MathSizeT::roundUp(userSize, cGPUPhysicalMemorySizeAlignment);
}

s32 GPUMemBlockMgr::calcGPUMemoryAlignment(s32 userAlignment) {
    return sead::Mathi::roundUpPow2(sead::Mathi::abs(userAlignment),
                                    cGPUPhysicalMemorySizeAlignment) *
           sead::Mathi::sign(userAlignment);
}

GPUMemBlockMgrHeapEx::GPUMemBlockMgrHeapEx(sead::Heap* p_heap)
    : sead::IDisposer(p_heap, sead::IDisposer::HeapNullOption::AlwaysUseSpecifiedHeap) {
    mAllowSharing = 1;
    mMemoryPoolHeapHead = nullptr;
    mMemoryPoolHeapTail = nullptr;
}

MemoryPoolType MemoryPoolType::convert(MemoryAttribute attribute) {
    // Flags that make the GPU view of the memory uncached.
    constexpr u32 cGpuUncachedMask = 0x111;
    // Flags that make the CPU view of the memory uncached.
    constexpr u32 cCpuUncachedMask = 0x73;
    constexpr u32 cCachedGPUMemFlags = 0x24;
    constexpr u32 cUncachedGPUMemFlags = 0x14;
    constexpr u32 cUncachedCPUMemFlag = 0x2;
    constexpr u32 cCachedCPUMemFlag = 0x4;
    constexpr u32 cPhysicalMemFlags = 0x109;
    constexpr u32 cCompressibleMemFlag = 0x80;

    u32 attributeValue = static_cast<u32>(attribute);

    MemoryPoolType type = (attributeValue & cGpuUncachedMask) == 0 ?
                              MemoryPoolType(cCachedGPUMemFlags) :
                              MemoryPoolType(cUncachedGPUMemFlags);
    if (attributeValue & cCpuUncachedMask)
        type = MemoryPoolType((static_cast<u32>(type) & 0x30) | cUncachedCPUMemFlag);
    if (attributeValue & static_cast<u32>(MemoryAttribute::CompressibleMemory))
        driver::NVNMgr::instance()->setMemoryPoolSettingTexture(&type);
    if (attributeValue & static_cast<u32>(MemoryAttribute::CpuCached))
        type = MemoryPoolType((static_cast<u32>(type) & ~0x7u) | cCachedCPUMemFlag);
    if (attributeValue & static_cast<u32>(MemoryAttribute::MemoryReserved))
        type = MemoryPoolType(cPhysicalMemFlags);
    if (attributeValue & static_cast<u32>(MemoryAttribute::CompressibleMemory))
        type.set(cCompressibleMemFlag);
    return type;
}

MemoryPool::MemoryPool() : mMemoryType(0) {}

void MemoryPool::initialize(void* storage_1, u64 storage_2, const MemoryPoolType& flags) {
    u32 driverFlags = static_cast<u32>(flags) & 0x0fffffff;

    NVNmemoryPoolBuilder builder;
    nvnMemoryPoolBuilderSetDefaults(&builder);
    nvnMemoryPoolBuilderSetDevice(&builder, sead::GraphicsNvn::instance()->getNvnDevice());
    nvnMemoryPoolBuilderSetFlags(&builder, driverFlags);
    nvnMemoryPoolBuilderSetStorage(&builder, storage_1, storage_2);
    driver::NVNMgr::instance()->nvnMemoryPoolInitialize(&mDriverPool, &builder);
    mMemoryType = flags | 0x80000000;
}

void MemoryPool::initialize(void* map_virtual_1, u64 storage, const MemoryPoolType& flags,
                            const MemoryPool& map_virtual_2, s32 map_virtual_3) {
    // A virtual pool cannot be accessed by the CPU and is backed by the given memory pool.
    constexpr u32 cVirtualMemFlags = 0x201;

    u32 driverFlags = (static_cast<u32>(flags) & 0x0ffffdf8) | cVirtualMemFlags;
    u32 accessFlags = static_cast<u32>(flags) & 0x70000000;

    NVNmemoryPoolBuilder builder;
    nvnMemoryPoolBuilderSetDefaults(&builder);
    nvnMemoryPoolBuilderSetDevice(&builder, sead::GraphicsNvn::instance()->getNvnDevice());
    nvnMemoryPoolBuilderSetFlags(&builder, driverFlags);
    nvnMemoryPoolBuilderSetStorage(&builder, nullptr, storage);
    driver::NVNMgr::instance()->nvnMemoryPoolInitialize(&mDriverPool, &builder);

    MemoryPoolVirtualMappingRequest request;
    request.memoryPool = &map_virtual_2;
    request.virtualAddress = nullptr;
    request.offset = 0;
    request.size = storage;
    request.alignment = map_virtual_3;
    // The driver wants the system tick to have advanced before a virtual mapping is created.
    nn::os::GetSystemTick();
    nn::os::GetSystemTick();
    nvnMemoryPoolMapVirtual(&mDriverPool, 1, reinterpret_cast<const NVNmappingRequest*>(&request));

    mMemoryType = accessFlags | driverFlags | 0x80000000;
}

void MemoryPool::finalize() {
    if (static_cast<u32>(mMemoryType) & 0x80000000) {
        nvnMemoryPoolFinalize(&mDriverPool);
        mMemoryType = static_cast<u32>(mMemoryType) & 0x7fffffff;
    }
}

// NON_MATCHING: identical logic; the compiler assigns the manager and the management area size to
// the other of the same two registers and merges the two stores that build the heap name temporary,
// which makes the encoding one instruction shorter.
MemoryPoolHeap* MemoryPoolHeap::create(u64 size, s32 alignment, u64 reservedSize,
                                       s32 reservedAlignment, u64 minSize, u64 maxBlocks,
                                       const MemoryPoolType& type,
                                       GPUMemBlockMgrHeapEx* p_manager) {
    u64 maxSize = sead::MathSizeT::max(size, minSize);
    u64 blockCount = (maxSize - reservedSize < cMemoryPoolBlockSize) ?
                         1 :
                         sead::MathSizeT::min(maxSize / cMemoryPoolBlockSize, maxBlocks);

    u64 mgmtSize = sead::SeparateHeap::getManagementAreaSize(blockCount);

    MemoryPoolHeap* self = static_cast<MemoryPoolHeap*>(
        p_manager->getHeap()->tryAlloc(mgmtSize + sizeof(MemoryPoolHeap), 8));
    if (self == nullptr)
        return nullptr;

    void* buffer = p_manager->getHeap()->tryAlloc(maxSize, alignment);
    if (buffer == nullptr)
        return nullptr;

    return new (self) MemoryPoolHeap(buffer, maxSize, mgmtSize, type, p_manager);
}

// NON_MATCHING: identical logic; the compiler keeps the pointers of the list search in a different
// set of registers and evaluates the outcome of the search with a conditional select instead of a
// branch, which makes the encoding three instructions shorter.
void GPUMemBlockMgrHeapEx::freeMemoryPoolHeap(MemoryPoolHeap* p_heap) {
    sead::CriticalSection* p_cs = nullptr;
    if (getHeap()->isLockEnabled()) {
        p_cs = &mCS;
        p_cs->lock();
    }

    MemoryPoolHeap* p_node = mMemoryPoolHeapHead;
    MemoryPoolHeap* p_prev = nullptr;
    if (p_node != nullptr) {
        while (p_node != p_heap) {
            p_prev = p_node;
            p_node = p_node->mpNext;
            if (p_node == nullptr)
                break;
        }
    }

    if (p_node != nullptr) {
        if (p_prev == nullptr)
            mMemoryPoolHeapHead = p_node->mpNext;
        else
            p_prev->mpNext = p_node->mpNext;

        if (mMemoryPoolHeapTail == p_node) {
            if (p_prev == nullptr)
                p_prev = mMemoryPoolHeapHead;
            mMemoryPoolHeapTail = p_prev;
        }
    } else {
        p_heap = nullptr;
    }

    if (p_cs != nullptr)
        p_cs->unlock();

    p_heap->~MemoryPoolHeap();
    getHeap()->free(p_heap);
}

// NON_MATCHING: identical logic; the compiler allocates the values to a different set of registers
// and needs one callee-saved register less for the critical section pointer, so the stack frame and
// the prologue differ.
GPUMemBlockMgrHeapEx::~GPUMemBlockMgrHeapEx() {
    sead::CriticalSection* p_cs = nullptr;
    if (getHeap()->isLockEnabled()) {
        p_cs = &mCS;
        p_cs->lock();
    }

    // Destroying a pool heap leaves its link to the next one intact, so the list can be walked
    // while the pools are torn down.
    for (MemoryPoolHeap* p_heap = mMemoryPoolHeapHead; p_heap != nullptr; p_heap = p_heap->mpNext)
        p_heap->~MemoryPoolHeap();

    if (p_cs != nullptr)
        p_cs->unlock();

    GPUMemBlockMgr* p_mgr = GPUMemBlockMgr::instance();
    p_mgr->mCS.lock();

    s32 index = 0;
    GPUMemBlockMgrHeapEx* p_heap_ex = p_mgr->findGPUMemBlockMgrHeapEx_(getHeap(), &index);
    if (p_heap_ex != nullptr &&
        static_cast<u32>(p_mgr->mMngrHeaps.size()) > static_cast<u32>(index))
        p_mgr->mMngrHeaps.erase(index, 1);

    p_mgr->mCS.unlock();
}

}  // namespace agl::detail
