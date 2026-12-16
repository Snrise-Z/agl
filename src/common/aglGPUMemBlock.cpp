#include "common/aglGPUMemBlock.h"

#include <nn/gfx/gfx_MemoryPool.h>
#include <basis/seadNew.h>
#include <heap/seadHeapMgr.h>
#include <math/seadVector.h>
#include <prim/seadPtrUtil.h>
#include "KingSystem/Graphics/aglFxOccludedEffectMgr.h"
#include "KingSystem/Graphics/aglFxOcclusionRenderer.h"
#include "KingSystem/Graphics/aglOcclusionQuery.h"
#include "KingSystem/Graphics/gfxLocationalLightMgr.h"
#include "KingSystem/Graphics/gfxNoiseGauge.h"
#include "detail/aglGPUMemBlockMgr.h"
#include "detail/aglMemoryPoolHeap.h"
#include "effect/aglFxDecalSimple.h"
#include "effect/aglFxRadialBlur.h"
#include "postfx/aglAutoExposureVtx.h"
#include "postfx/aglDepthOfField.h"
#include "utility/aglPrimitiveShape.h"

// The SDK declares TInteroperation's members in a class, which makes them private, but agl is
// meant to call them. nnsdk is read-only, so re-declare the class as a struct for this include.
#define class struct
#include <nn/gfx/gfx_Interoperation-api.nvn.8.h>
#undef class

namespace agl {

GPUMemBlockBase::GPUMemBlockBase() {
    mpTail = nullptr;
    mAttribute = 0;
    mFlags = 0;
    mpMemoryPool = nullptr;
    mMemoryPoolHeap = nullptr;
    mMemoryBuffer = nullptr;
    mMemoryBufferSize = 0;
}

void GPUMemBlockBase::clear() {
    mpTail = nullptr;
    mpMemoryPool = nullptr;
    mMemoryPoolHeap = nullptr;
    mMemoryBuffer = nullptr;
    mMemoryBufferSize = 0;
    mFlags &= ~1;
    mAttribute = 0;
}

GPUMemBlockBase::~GPUMemBlockBase() {
    if (mMemoryBuffer != nullptr) {
        if (mMemoryPoolHeap != nullptr)
            mMemoryPoolHeap->freeToHeap(this);
        else {
            mpMemoryPool->finalize();
            if ((mFlags & 0x3) == 0 && mMemoryBuffer != nullptr)
                operator delete(mMemoryBuffer);
        }
        clear();
    }

    if ((mFlags & 0x2) != 0) {
        mpMemoryPool->finalize();
        if (mpMemoryPool != nullptr)
            operator delete(mpMemoryPool);
        mpMemoryPool = nullptr;
    }
}

void GPUMemBlockBase::freeBuffer() {
    if (mMemoryBuffer != nullptr) {
        if (mMemoryPoolHeap != nullptr)
            mMemoryPoolHeap->freeToHeap(this);
        else {
            mpMemoryPool->finalize();
            if ((mFlags & 0x3) == 0 && mMemoryBuffer != nullptr)
                operator delete(mMemoryBuffer);
        }
        clear();
    }
}

void GPUMemBlockBase::allocBuffer_(u64 size, sead::Heap* heap, s32 alignment,
                                   MemoryAttribute attribute) {
    if (heap == nullptr)
        heap = sead::HeapMgr::instance()->getCurrentHeap();

    clear();

    if (size != 0 &&
        detail::GPUMemBlockMgr::instance()->tryAllocMemory(this, heap, size, alignment, attribute))
        mAttribute = static_cast<u16>(attribute);

    mAttribute = static_cast<u16>(attribute);
}

bool GPUMemBlockBase::tryAllocBuffer_(u64 size, sead::Heap* heap, s32 alignment,
                                      MemoryAttribute attribute) {
    clear();

    if (size == 0)
        return true;

    if (!detail::GPUMemBlockMgr::instance()->tryAllocMemory(this, heap, size, alignment, attribute))
        return false;

    mAttribute = static_cast<u16>(attribute);
    return true;
}

void GPUMemBlockBase::setBuffer_(u64 size, void* buffer, void* memory_pool_buffer,
                                 MemoryAttribute attribute) {
    clear();

    if (size == 0)
        return;

    mMemoryBuffer = buffer;
    mMemoryBufferSize = size;

    detail::MemoryPool* pool =
        new (sead::PtrUtil::align(memory_pool_buffer, 8)) detail::MemoryPool();
    mpMemoryPool = pool;

    void* memory = mMemoryBuffer;
    detail::MemoryPoolType type = detail::MemoryPoolType::convert(attribute);
    pool->initialize(memory, size, type);

    mFlags |= 0x1;
}

void GPUMemBlockBase::setVirtual_(u64 size, sead::Heap* heap, MemoryAttribute attribute,
                                  GPUMemVoidAddr addr, s32 alignment) {
    if (size == 0)
        return;

    mMemoryBuffer = reinterpret_cast<GPUMemBlockBase*>(addr.mAddress)->mMemoryBuffer;
    mMemoryBufferSize = size;

    detail::MemoryPool* pool = new (heap, 8) detail::MemoryPool();
    mpMemoryPool = pool;

    void* memory = mMemoryBuffer;
    detail::MemoryPoolType type = detail::MemoryPoolType::convert(attribute);
    pool->initialize(memory, size, type,
                     *reinterpret_cast<GPUMemBlockBase*>(addr.mAddress)->mpMemoryPool, alignment);

    mFlags |= 0x2;
}

void GPUMemBlockBase::initializeGfxMemoryPool(nn::gfx::MemoryPool* memory_pool) const {
    nn::gfx::MemoryPool::DataType* data = memory_pool->ToData();
    if (data->state)
        data->state = nn::gfx::MemoryPool::DataType::State_NotInitialized;

    void* memory = mMemoryPoolHeap != nullptr ? mMemoryPoolHeap->mMemoryBuffer : mMemoryBuffer;
    nn::gfx::TInteroperation<nn::gfx::DefaultApi>::ConvertToGfxMemoryPool(
        memory_pool, reinterpret_cast<NVNmemoryPool*>(mpMemoryPool), memory);
}

int GPUMemBlockBase::addList(GPUMemBlockBase* block) {
    GPUMemBlockBase* node = this;
    GPUMemBlockBase* prev;
    int count = 1;
    do {
        prev = node;
        node = node->mpTail;
        count++;
    } while (node != nullptr);
    prev->mpTail = block;
    return count;
}

void GPUMemBlockBase::setMemoryPool(void* buffer, u64 size, detail::MemoryPool* pool) {
    mMemoryBuffer = buffer;
    mMemoryBufferSize = size;
    mpMemoryPool = pool;
}

void GPUMemBlockBase::setMemoryPoolHeap(void* buffer, u64 size, detail::MemoryPoolHeap* heap) {
    detail::MemoryPool* pool = &heap->mMemoryPool;
    mMemoryBuffer = buffer;
    mMemoryBufferSize = size;
    mpMemoryPool = pool;
    mMemoryPoolHeap = heap;
    heap->pushBack(this);
}

u64 GPUMemBlockBase::getByteOffset() const {
    if (mMemoryPoolHeap == nullptr)
        return 0;

    return reinterpret_cast<u64>(mMemoryBuffer) -
           reinterpret_cast<u64>(mMemoryPoolHeap->mMemoryBuffer);
}

// The destructors of these GPU memory blocks are not emitted by their owning classes, either
// because the class has not been decompiled yet or because its destructor is inlined, so
// instantiate the block destructors here.
template class GPUMemBlockT<fx::OccludedEffectMgr::Vtx>;
template class GPUMemBlockT<fx::OcclusionRenderer::OcclVtx>;
template class GPUMemBlockT<fx::RadialBlur::Vertex>;
template class GPUMemBlockT<pfx::AutoExposureVtx>;
template class GPUMemBlockT<pfx::DepthOfField::Vertex>;
template class GPUMemBlockT<utl::PrimitiveShape::Vertex>;
template class GPUMemBlockT<sead::Vector4f>;
template class GPUMemBlockT<u32>;
template class GPUMemBlockT<NVNcounterData>;
template class GPUMemBlockT<cull::OcclusionQuery::QueryData>;
template class GPUMemBlockT<fx::DecalSimple::PrimMat>;
template class GPUMemBlockT<ksys::gfx::LocationalLightMgr>;
template class GPUMemBlockT<ksys::gfx::NoiseGauge>;
template class GPUMemBlock<fx::OccludedEffectMgr::Vtx>;
template class GPUMemBlock<fx::OcclusionRenderer::OcclVtx>;
template class GPUMemBlock<fx::RadialBlur::Vertex>;
template class GPUMemBlock<pfx::AutoExposureVtx>;
template class GPUMemBlock<pfx::DepthOfField::Vertex>;
template class GPUMemBlock<utl::PrimitiveShape::Vertex>;
template class GPUMemBlock<fx::DecalSimple::PrimMat>;
template class GPUMemBlock<sead::Vector4f>;
template class GPUMemBlock<u8>;
template class GPUMemBlock<u16>;
template class GPUMemBlock<u32>;
template class GPUMemBlock<NVNcounterData>;
template class GPUMemBlock<cull::OcclusionQuery::QueryData>;
template class GPUMemBlock<ksys::gfx::LocationalLightMgr>;
template class GPUMemBlock<ksys::gfx::NoiseGauge>;

}  // namespace agl
