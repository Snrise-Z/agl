#include "common/aglInitialize.h"

#include <heap/seadHeapMgr.h>
#include <resource/seadArchiveRes.h>
#include "detail/aglDynamicUniformBlock.h"
#include "detail/aglFileIOMgr.h"
#include "detail/aglGPUMemBlockMgr.h"
#include "detail/aglPrivateResource.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "driver/aglNVNMgr.h"
#include "utility/aglDebugTextureDrawer.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglPrimitiveVertex.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl {

namespace {

/// Returns the heap to use for singleton allocations: the requested heap, or the current heap.
sead::Heap* getHeap(sead::Heap* heap) {
    if (heap == nullptr)
        heap = sead::HeapMgr::instance()->getCurrentHeap();
    // The original probes the heap's free size before each allocation.
    heap->getFreeSize();
    return heap;
}

}  // namespace

InitArg::InitArg()
    : mHeap(nullptr), mWorkHeapSize(0x800000), mDebugHeap(nullptr), mDebugHeapSize(0x3000000),
      mDynamicTextureCount(0x100), mDynamicTextureAllocSize(0x2000000),
      mDynamicTextureHeapSize(0x2000000), mDynamicUniformBlockHeapSize(0x100000),
      mMinBlockSize(0x1000), mReserved0(0x10), mReserved1(0x80),
      mName(sead::SafeStringBase<char>::cEmptyString), mArchiveOptions(true),
      mFileIOCheckout(false), mReserved2(false) {}

void Initialize(const InitArg& arg) {
    sead::Heap* p_heap = arg.mHeap;
    sead::Heap* heap = getHeap(p_heap);
    detail::GPUMemBlockMgr::createInstance(heap);
    detail::GPUMemBlockMgr::instance()->initialize(heap, arg.mDebugHeap);
    detail::GPUMemBlockMgr::instance()->setMinBlockSize(arg.mMinBlockSize);

    heap = getHeap(p_heap);
    driver::NVNMgr::createInstance(heap);
    driver::NVNMgr::instance()->initialize(heap, arg.mDebugHeap);

    heap = getHeap(p_heap);
    detail::PrivateResource::createInstance(heap);
    detail::PrivateResource::instance()->initialize(heap, arg.mDebugHeap, arg.mWorkHeapSize,
                                                    arg.mDebugHeapSize);

    heap = getHeap(p_heap);
    detail::RootNode::createInstance(heap);
    detail::RootNode::instance()->initialize(heap, arg.mName);

    heap = getHeap(p_heap);
    detail::ShaderHolder::createInstance(heap);
    detail::ShaderHolder::instance()->setArchiveOptions(arg.mArchiveOptions);

    heap = getHeap(p_heap);
    utl::DynamicTextureAllocator::createInstance(heap);
    utl::DynamicTextureAllocator::instance()->initialize(
        arg.mDynamicTextureCount, arg.mDynamicTextureAllocSize, arg.mDynamicTextureHeapSize, heap,
        arg.mDebugHeap);

    heap = getHeap(p_heap);
    detail::DynamicUniformBlock::createInstance(heap);
    detail::DynamicUniformBlock::instance()->initialize(arg.mDynamicUniformBlockHeapSize, heap);

    if (arg.mDebugHeap != nullptr) {
        utl::DebugTextureDrawer::createInstance(arg.mDebugHeap);
        utl::DebugTextureDrawer::instance()->initialize(arg.mDebugHeap);
    }

    heap = getHeap(p_heap);
    utl::PrimitiveTexture::createInstance(heap);
    utl::PrimitiveTexture::instance()->initialize(heap);

    heap = getHeap(p_heap);
    utl::PrimitiveShape::createInstance(heap);
    utl::PrimitiveShape::instance()->initialize(heap);

    heap = getHeap(p_heap);
    utl::VertexAttributeHolder::createInstance(heap);
    utl::VertexAttributeHolder::instance()->initialize(heap);

    heap = getHeap(p_heap);
    utl::PrimitiveVertex::createInstance(heap);
    utl::PrimitiveVertex::instance()->initialize(heap);

    detail::FileIOMgr::CreateArg create_arg;
    create_arg.mEnableCheckout = arg.mFileIOCheckout;
    detail::FileIOMgr::createInstance(p_heap);
    detail::FileIOMgr::instance()->initialize(create_arg, arg.mDebugHeap);
}

void Finalize() {
    utl::VertexAttributeHolder::deleteInstance();
    detail::ShaderHolder::deleteInstance();
    utl::PrimitiveTexture::deleteInstance();
    utl::PrimitiveVertex::deleteInstance();
    utl::PrimitiveShape::deleteInstance();
    utl::DynamicTextureAllocator::deleteInstance();
    utl::DebugTextureDrawer::deleteInstance();
    detail::FileIOMgr::deleteInstance();
    detail::PrivateResource::deleteInstance();
    detail::RootNode::deleteInstance();
    detail::GPUMemBlockMgr::deleteInstance();
    driver::GraphicsDriverMgr::deleteInstance();
}

void LoadResource(sead::ArchiveRes* archive_res) {
    sead::Heap* work_heap = detail::PrivateResource::instance()->getWorkHeap();
    detail::PrivateResource::instance()->createArchive(archive_res);
    detail::ShaderHolder::instance()->initialize(archive_res, work_heap);
}

void AppendRootNodeToOR(sead::hostio::Node* node) {}

}  // namespace agl
