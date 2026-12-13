#pragma once

#include "common/aglTextureData.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglTextureMemoryAllocator.h"

namespace agl {
class DrawContext;
}

namespace agl::utl {

class TextureDataEx : public agl::TextureData {
public:
    void initialize(TextureFormat format, TextureType type, u32 width, u32 height,
                    u32 mip_level_num, MultiSampleType multi_sample_type, u32 depth,
                    GPUMemVoidAddr* image_addr, u32 flags);
    void reset(DrawContext* draw_context, const sead::SafeString& name, bool update_image,
               u32 last_used_time);

private:
    TextureMemoryAllocator::MemoryBlock* mMemoryBlock;  // 0x128
    TextureMemoryAllocator::AllocateArg mAllocateArg;   // 0x130
    DynamicTextureAllocator::Context* mContext;         // 0x150
    sead::SafeString mName;                             // 0x158
    u32 mAllocatedSize;                                 // 0x168
    u8 _16c[0x189 - 0x16c];
    u8 mIndex;           // 0x189
    u8 mAllocatorIndex;  // 0x18a
    u8 mMipLevelNum;     // 0x18b
    u8 mFormatFlags;     // 0x18c
    u8 _18d;
    u16 mLastUsedTime;  // 0x18e
    u8 mFlags;          // 0x190
    u8 _191;
    u8 mStateFlags;  // 0x192
};

}  // namespace agl::utl
