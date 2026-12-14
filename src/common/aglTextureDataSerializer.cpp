#include "common/aglTextureDataSerializer.h"

#include <cstring>
#include <heap/seadHeap.h>
#include <math/seadMathCalcCommon.h>

#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglTGAFooter.h"
#include "common/aglTGAHeader.h"
#include "common/aglTextureData.h"
#include "detail/aglPrivateResource.h"
#include "driver/aglNVNMgr.h"

namespace agl {

bool TextureDataSerializerTGA::serialize(DrawContext* draw_context, TextureDataSerializeInfo* info,
                                         TGAFormat format, bool flip, const TextureData& texture,
                                         sead::Heap* heap, sead::Heap* debug_heap) {
    return writeTgaToBuffer(draw_context, info, format, flip, texture, heap, debug_heap);
}

bool TextureDataSerializerTGA::serializeWithDebugHeap(DrawContext* draw_context,
                                                      TextureDataSerializeInfo* info,
                                                      TGAFormat format, bool flip,
                                                      const TextureData& texture,
                                                      sead::Heap* heap) {
    return writeTgaToBuffer(draw_context, info, format, flip, texture, heap,
                            detail::PrivateResource::instance()->getDebugHeap());
}

// NON_MATCHING: the logic is identical; only code generation differs. The compiler allocates
// registers and schedules the header/footer stores differently and unrolls the 24 bpp and 32 bpp
// copy loops, and it rounds the allocation size with a wider mask immediate.
bool TextureDataSerializerTGA::writeTgaToBuffer(DrawContext* draw_context,
                                                TextureDataSerializeInfo* info, TGAFormat format,
                                                bool flip, const TextureData& texture,
                                                sead::Heap* heap, sead::Heap* debug_heap) {
    u8 bit_depth;
    switch (format) {
    case TGAFormat::cTGAFormat_8bit:
        bit_depth = 8;
        break;
    case TGAFormat::cTGAFormat_24bit:
        bit_depth = 24;
        break;
    case TGAFormat::cTGAFormat_32bit:
        bit_depth = 32;
        break;
    default:
        bit_depth = 32;
        break;
    }

    const u16 width = sead::Mathu::max(texture.mSurface.mWidth, u32(1));
    const u16 height = sead::Mathi::max(texture.getMinHeight_(), texture.mSurface.mHeight);

    const u32 pixel_count = width * height;
    const u32 image_size = pixel_count * bit_depth / 8;
    const u32 buffer_size = image_size + sizeof(TGAHeader) + sizeof(TGAFooter);
    info->mSize = buffer_size;

    u8* buffer = static_cast<u8*>(heap->alloc((buffer_size + 0x3f) & ~0x3fu, 0x40));
    info->mBuffer = buffer;

    memset(buffer, 0, sizeof(TGAHeader));

    TGAHeader* header = reinterpret_cast<TGAHeader*>(buffer);
    if (format <= TGAFormat::cTGAFormat_32bit) {
        u8 image_type;
        switch (format) {
        case TGAFormat::cTGAFormat_8bit:
            image_type = 3;
            break;
        case TGAFormat::cTGAFormat_24bit:
        case TGAFormat::cTGAFormat_32bit:
            image_type = 2;
            break;
        }
        header->mImageType = image_type;
    }

    header->mHeight = height;
    header->mWidth = width;
    header->mPixelDepth = bit_depth;
    header->mImageDescriptor = 8;

    TGAFooter* footer = reinterpret_cast<TGAFooter*>(buffer + sizeof(TGAHeader) + image_size);
    footer->mExtensionAreaOffset = 0;
    footer->mDeveloperDirOffset = 0;
    memcpy(footer->mSignature, "TRUEVISION-XFILE.", sizeof(footer->mSignature));

    GPUMemBlock<u8>* mem_block = new (debug_heap, 8) GPUMemBlock<u8>;
    if (!mem_block->tryAllocBuffer_(
            sead::Mathu::max(texture.mSurface.mStorageSize, pixel_count * 4), debug_heap, 0x2000,
            MemoryAttribute::CpuUncached))
        return false;

    GPUMemAddrBase addr(*mem_block, 0);
    if (!addr.isValid())
        return false;

    u8* src = addr.getAlignmentAddress();
    driver::NVNMgr::instance()->toLinearSync(addr.getVoidAddr(), texture);

    u8* dst = buffer + sizeof(TGAHeader);
    switch (bit_depth / 8) {
    case 1:
        for (u32 y = 0; y < height; ++y) {
            const u8* src_row = src + (flip ? height - 1 - y : y) * width * 4;
            u8* dst_row = dst + y * width;
            for (u32 x = 0; x < width; ++x) {
                *dst_row = *src_row;
                src_row += 4;
                ++dst_row;
            }
        }
        break;

    case 3:
        for (u32 y = 0; y < height; ++y) {
            const u8* src_row = src + (flip ? height - 1 - y : y) * width * 4;
            u8* dst_row = dst + y * width * 3;
            for (u32 x = 0; x < width; ++x) {
                dst_row[0] = src_row[2];
                dst_row[1] = src_row[1];
                dst_row[2] = src_row[0];
                src_row += 4;
                dst_row += 3;
            }
        }
        break;

    case 4:
        for (u32 y = 0; y < height; ++y) {
            const u8* src_row = src + (flip ? height - 1 - y : y) * width * 4;
            u8* dst_row = dst + y * width * 4;
            for (u32 x = 0; x < width; ++x) {
                dst_row[0] = src_row[2];
                dst_row[1] = src_row[1];
                dst_row[2] = src_row[0];
                dst_row[3] = src_row[3];
                src_row += 4;
                dst_row += 4;
            }
        }
        break;

    default:
        break;
    }

    addr.deleteGPUMemBlock();
    return true;
}

}  // namespace agl
