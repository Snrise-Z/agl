#include "utility/aglDynamicTextureAllocator.h"

#include <mc/seadCoreInfo.h>
#include "detail/aglRootNode.h"

namespace agl::utl {

// The constructor is defined here, next to the singleton entry points, so that createInstance can
// inline it the same way the original does.
DynamicTextureAllocator::DynamicTextureAllocator() {
    mFlags |= 0x200;
    detail::RootNode::setNodeMeta(this, "Icon=TEXTURE");
}

SEAD_SINGLETON_DISPOSER_IMPL(DynamicTextureAllocator)

TextureData* DynamicTextureAllocator::alloc(DrawContext* draw_context, const sead::SafeString& name,
                                            TextureFormat format, u32 width, u32 height, u32 depth,
                                            GPUMemVoidAddr* gpu_mem_addr,
                                            AllocateType allocate_type, bool, bool compress) {
    s32 core_id = sead::CoreInfo::getCurrentCoreId();
    return alloc_(draw_context, &mContexts[core_id], name, format, TextureType::cTextureType_2D,
                  width, height, depth, static_cast<MultiSampleType>(0), 1, gpu_mem_addr, true,
                  allocate_type, false, compress);
}

TextureData* DynamicTextureAllocator::allocWithoutContext(
    DrawContext* draw_context, const sead::SafeString& name, TextureFormat format, u32 width,
    u32 height, u32 depth, GPUMemVoidAddr* gpu_mem_addr, AllocateType allocate_type, bool,
    bool compress) {
    return alloc_(draw_context, &mContexts[3], name, format, TextureType::cTextureType_2D, width,
                  height, depth, static_cast<MultiSampleType>(0), 1, gpu_mem_addr, false,
                  allocate_type, false, compress);
}

// NON_MATCHING: the context base address is recomputed after the size check instead of staying
// live in a register; the logic is identical.
u64 DynamicTextureAllocator::getUseSize() const {
    s32 core_id = sead::CoreInfo::getCurrentCoreId();
    const Context& context = mContexts[core_id];
    if (context.mAllocators.size() != 0)
        return context.mAllocators[0].mAllocatedSize;
    return 0;
}

void DynamicTextureAllocator::dump() const {
    dump_(sead::CoreInfo::getCurrentCoreId());
}

}  // namespace agl::utl
