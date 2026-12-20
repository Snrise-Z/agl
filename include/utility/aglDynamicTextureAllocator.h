#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include <thread/seadCriticalSection.h>
#include "common/aglDisplayList.h"
#include "common/aglTextureEnum.h"
#include "utility/aglTextureMemoryAllocator.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

namespace agl::utl {

// TODO: this class has been decompiled only for the parts needed by the singleton entry points;
// most data members are still unnamed.
class DynamicTextureAllocator : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(DynamicTextureAllocator)

public:
    enum class AllocateType {};

    class Context {
    public:
        sead::Buffer<TextureMemoryAllocator> mAllocators;  // 0x0
        agl::DisplayList mDisplayList;                     // 0x10

        /// Whether this context cannot take more GPU work, in which case the filter chain skips
        /// drawing.
        bool isOverflowed() const { return (mIsOverflowed & 1) != 0; }

    private:
        u8 _270[0xc];  // 0x270
        // The rest of the word is unused. The flag is read across threads.
        volatile u32 mIsOverflowed = 0;  // 0x27c
        u8 _280[0x8];                    // 0x280
    };

    DynamicTextureAllocator();
    virtual ~DynamicTextureAllocator();

    void initialize(s32 max_texture_count, u64 texture_alloc_size, u64 heap_size, sead::Heap* heap,
                    sead::Heap* debug_heap);

    TextureData* alloc(DrawContext* draw_context, const sead::SafeString& name,
                       TextureFormat format, u32 width, u32 height, u32 depth,
                       GPUMemVoidAddr* gpu_mem_addr, AllocateType allocate_type, bool,
                       bool compress);
    /// Allocates a 2D array texture of the given array size.
    TextureData* allocArray(DrawContext* draw_context, const sead::SafeString& name,
                            TextureFormat format, u32 width, u32 height, u32 array_size, u32 depth,
                            GPUMemVoidAddr* gpu_mem_addr, AllocateType allocate_type, bool,
                            bool compress);
    TextureData* allocArrayWithoutContext(DrawContext* draw_context, const sead::SafeString& name,
                                          TextureFormat format, u32 width, u32 height,
                                          u32 array_size, u32 depth, GPUMemVoidAddr* gpu_mem_addr,
                                          AllocateType allocate_type, bool, bool compress);
    /// Allocates a cube map array holding a single cube map of the given face size.
    TextureData* allocCube(DrawContext* draw_context, const sead::SafeString& name,
                           TextureFormat format, u32 size, u32 mip_level_num,
                           GPUMemVoidAddr* gpu_mem_addr, AllocateType allocate_type, bool,
                           bool compress);
    TextureData* allocCubeWithoutContext(DrawContext* draw_context, const sead::SafeString& name,
                                         TextureFormat format, u32 size, u32 mip_level_num,
                                         GPUMemVoidAddr* gpu_mem_addr, AllocateType allocate_type,
                                         bool, bool compress);
    /// Allocates a render target texture with the given number of samples. Multisampled render
    /// targets cannot be owned by a DrawContext, so they are always allocated without one.
    TextureData* allocMultiSampleWithoutContext(DrawContext* draw_context,
                                                const sead::SafeString& name, TextureFormat format,
                                                u32 width, u32 height,
                                                MultiSampleType multi_sample_type,
                                                GPUMemVoidAddr* gpu_mem_addr,
                                                AllocateType allocate_type, bool, bool compress);
    TextureData* allocWithoutContext(DrawContext* draw_context, const sead::SafeString& name,
                                     TextureFormat format, u32 width, u32 height, u32 depth,
                                     GPUMemVoidAddr* gpu_mem_addr, AllocateType allocate_type, bool,
                                     bool compress);
    TextureData* alloc_(DrawContext* draw_context, Context* context, const sead::SafeString& name,
                        TextureFormat format, TextureType texture_type, u32 width, u32 height,
                        u32 depth, MultiSampleType multisample_type, u32 array_size,
                        GPUMemVoidAddr* gpu_mem_addr, bool from_head, AllocateType allocate_type,
                        bool, bool compress);

    void free(const agl::TextureData* texture_data);

    /// The per-core context that owns the textures allocated on that core.
    Context& getContext(s32 core_id) { return mContexts[core_id]; }

    u64 getUseSize() const;
    void dump() const;
    void dump_(s32 index) const;

private:
    u32 mFlags = 0x40;                        // 0x28
    u8 _2c[4];                                // 0x2c
    Context mContexts[4];                     // 0x30
    u32 _a50 = 0;                             // 0xa50
    u8 _a54[4];                               // 0xa54
    u64 _a58 = 0;                             // 0xa58
    sead::CriticalSection mCriticalSection;   // 0xa60
    sead::CriticalSection mCriticalSection2;  // 0xaa0
    u32 _ae0 = 0;                             // 0xae0
    u8 _ae4[4];                               // 0xae4
    u64 _ae8 = 0;                             // 0xae8
    u64 _af0 = 0;                             // 0xaf0
    u32 _af8 = 0;                             // 0xaf8
    u8 _afc[4];                               // 0xafc
    u64 _b00 = 0;                             // 0xb00
    u32 _b08 = 0;                             // 0xb08
    u16 _b0c = 0;                             // 0xb0c
    u8 _b0e[2];                               // 0xb0e
    u32 _b10 = 0;                             // 0xb10
    u8 _b14[4];                               // 0xb14
    u64 _b18 = 0;                             // 0xb18
    u16 _b20 = 0;                             // 0xb20
    u8 _b22[6];                               // 0xb22
};
static_assert(sizeof(DynamicTextureAllocator::Context) == 0x288);
static_assert(sizeof(DynamicTextureAllocator) == 0xb28);

}  // namespace agl::utl
