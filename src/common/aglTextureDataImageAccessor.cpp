#include "common/aglTextureDataImageAccessor.h"

#include <basis/seadNew.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglDrawContext.h"
#include "common/aglTextureFormatInfo.h"
#include "detail/aglPrivateResource.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "utility/aglImageFilter2D.h"

namespace agl {

namespace {

// The format each source format has to be read back in: block compressed textures are expanded to
// an uncompressed format and float depth formats are read back as float. Indexed by the format
// itself for the formats from BC1_uNorm up to Depth_32.
const TextureFormat cPeekFormats[] = {
    TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,  // BC1_uNorm
    TextureFormat::cTextureFormat_R8_G8_B8_A8_SRGB,   // BC1_SRGB
    TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,  // BC2_uNorm
    TextureFormat::cTextureFormat_R8_G8_B8_A8_SRGB,   // BC2_SRGB
    TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,  // BC3_uNorm
    TextureFormat::cTextureFormat_R8_G8_B8_A8_SRGB,   // BC3_SRGB
    TextureFormat::cTextureFormat_R8_uNorm,           // BC4_uNorm
    TextureFormat::cTextureFormat_R8_sNorm,           // BC4_sNorm
    TextureFormat::cTextureFormat_R8_G8_uNorm,        // BC5_uNorm
    TextureFormat::cTextureFormat_R8_G8_sNorm,        // BC5_sNorm
    TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,  // BC7_uNorm
    TextureFormat::cTextureFormat_R8_G8_B8_A8_SRGB,   // BC7_SRGB
    TextureFormat::cTextureFormat_R16_float,          // Depth_16
    TextureFormat::cTextureFormat_R32_float,          // Depth_32
};

f32 fromBits(u32 bits) {
    return *reinterpret_cast<const f32*>(&bits);
}

/// Returns the packed component with the given index. The original accesses the vector components
/// by index as well, which keeps the component selection out of the data path.
u32 getPackedComponent(const sead::Vector4<u32>& packed, s32 i) {
    switch (i) {
    case 0:
        return packed.x;
    case 1:
        return packed.y;
    case 2:
        return packed.z;
    default:
        return packed.w;
    }
}

f32& getOutputComponent(sead::Vector4<f32>& out, s32 i) {
    switch (i) {
    case 0:
        return out.x;
    case 1:
        return out.y;
    case 2:
        return out.z;
    default:
        return out.w;
    }
}

/// Rebuilds the bit pattern of an unsigned floating point value that a packed component stores:
/// the exponent and mantissa are re-biased to single precision. A zero exponent is a denormal and
/// is normalized by shifting the mantissa up to the leading bit.
u32 decodeUnsignedFloatBits(u32 exp, u32 man, u32 man_bit, u32 man_shift) {
    if (exp == 0) {
        if (man != 0) {
            exp = 0x71;
            do {
                man <<= 1;
                --exp;
            } while ((man & man_bit) == 0);
            man &= man_bit - 2;
        }
    } else {
        exp += 0x70;
    }

    return (exp << 23) | (man << man_shift);
}

}  // namespace

TextureDataImageAccessor::TextureDataImageAccessor()
    : mTextureFormat(TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm), mImageRowPitch(0),
      mIsLinearTexture(false) {}

TextureDataImageAccessor::~TextureDataImageAccessor() {
    finalizeImageBuffer();
}

void TextureDataImageAccessor::finalizeImageBuffer() {
    if (!mIsLinearTexture && mImageAddr.isValid())
        mImageAddr.deleteGPUMemBlock();

    mIsLinearTexture = false;
    mImageAddr.invalidate();
}

// NON_MATCHING: identical logic; the compiler places the local TextureData in a different stack
// slot, which shifts the other locals and reorders the surrounding stores.
void TextureDataImageAccessor::initializeImageBuffer(const TextureData& texture_data,
                                                     sead::Heap* heap) {
    finalizeImageBuffer();

    TextureData image;

    const auto* data = static_cast<const TextureDataAccessor*>(&texture_data);

    mTextureFormat = static_cast<TextureFormat>(data->mTextureFormat);

    const u32 format_index = static_cast<u32>(mTextureFormat) -
                             static_cast<u32>(TextureFormat::cTextureFormat_BC1_uNorm);
    if (format_index <= static_cast<u32>(TextureFormat::cTextureFormat_Depth_32) -
                            static_cast<u32>(TextureFormat::cTextureFormat_BC1_uNorm))
        mTextureFormat = cPeekFormats[format_index];

    const u32 width = data->mSurface.mWidth > 1 ? data->mSurface.mWidth : 1;
    const u32 height = static_cast<u32>(
        sead::Mathi::max(texture_data.getMinHeight_(), static_cast<s32>(data->mSurface.mHeight)));

    image.initialize_(TextureType::cTextureType_2D, mTextureFormat, width, height, 1, 1,
                      static_cast<TextureAttribute>(1), static_cast<MultiSampleType>(0), true);

    if (heap == nullptr)
        heap = detail::PrivateResource::instance()->getWorkHeap();

    const auto* image_data = static_cast<const TextureDataAccessor*>(&image);
    GPUMemBlock<u8>* mem_block = new (heap, 8) GPUMemBlock<u8>;
    mem_block->allocBuffer_(image_data->mSurface.mStorageSize, heap,
                            image_data->mSurface.mAlignment, MemoryAttribute::CpuCached);

    GPUMemAddrBase addr(*mem_block, 0);
    mImageAddr = addr;
    image.setImagePtr(mImageAddr.getVoidAddr(), 0);

    mRenderTargetColor.applyTextureData(image);
    mImageRowPitch = image_data->mSurface.mRowPitch;
}

// NON_MATCHING: identical logic; the compiler schedules the three address field loads and stores
// interleaved instead of loading all three before storing them.
void TextureDataImageAccessor::setLinearTexture(TextureData* texture_data) {
    const auto* data = static_cast<const TextureDataAccessor*>(texture_data);

    // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
    mImageAddr = reinterpret_cast<const GPUMemAddrBase&>(data->mImageAddr);

    mTextureFormat = static_cast<TextureFormat>(data->mTextureFormat);
    mImageRowPitch = data->mSurface.mRowPitch;
    mIsLinearTexture = true;
}

// NON_MATCHING: identical logic; the size conversions are kept in general purpose instead of
// floating point registers and the render buffer field stores are ordered differently.
void TextureDataImageAccessor::updateImageBuffer(DrawContext* draw_context,
                                                 const TextureData& texture_data) const {
    const auto* data = static_cast<const TextureDataAccessor*>(&texture_data);

    const u32 width = data->mSurface.mWidth > 1 ? data->mSurface.mWidth : 1;
    const u32 height = static_cast<u32>(
        sead::Mathi::max(texture_data.getMinHeight_(), static_cast<s32>(data->mSurface.mHeight)));

    mRenderBuffer.setVirtualSize(sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));
    mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width, height);
    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    mTextureSampler.applyTextureData(texture_data);
    utl::ImageFilter2D::drawTexture(draw_context, mTextureSampler, viewport, sead::Vector2f::ones,
                                    sead::Vector2f::zero);

    mRenderTargetColor.invalidateGPUCache(draw_context);
}

void TextureDataImageAccessor::beginPeek(DrawContext* draw_context, const TextureData& texture_data,
                                         sead::Heap* heap) {
    initializeImageBuffer(texture_data, heap);
    updateImageBuffer(draw_context, texture_data);

    driver::GraphicsDriverMgr::instance()->waitDrawDone(draw_context);

    mRenderTargetColor.invalidateCPUCache();
}

// NON_MATCHING: identical logic; the loop is fully unrolled and the extracted components are
// written with an indexed store instead of the original's switch on the component order, and the
// pixel address arithmetic and the stores are scheduled differently. The component order is only
// ever 0..3 for the readback formats, so the indexed store is equivalent.
void TextureDataImageAccessor::peek(sead::Vector4<u32>* out, s32 x, s32 y) const {
    const u32 pixel_byte_size = TextureFormatInfo::getPixelByteSize(mTextureFormat);
    const u32 pixel_offset =
        mImageRowPitch * static_cast<u32>(y) + pixel_byte_size * static_cast<u32>(x);
    const u8* pixel = mImageAddr.getAlignmentAddress() + pixel_offset;

    // Components smaller than 32 bits are packed into the high end of a word so that peeling them
    // off always starts at a fixed bit offset.
    u32 packed;
    if (pixel_byte_size == 1) {
        packed = static_cast<u32>(pixel[0]) << 24;
        pixel = reinterpret_cast<const u8*>(&packed);
    } else if (pixel_byte_size == 2) {
        packed = (static_cast<u32>(pixel[1]) << 24) | (static_cast<u32>(pixel[0]) << 16);
        pixel = reinterpret_cast<const u8*>(&packed);
    }

    u32 bit_offset = 0;
    for (s32 i = 0; i < 4; ++i) {
        if (static_cast<u32>(i) < TextureFormatInfo::getComponentNum(mTextureFormat)) {
            const u32 order = TextureFormatInfo::getComponentOrder(mTextureFormat, i);
            const u32 bit_size = TextureFormatInfo::getComponentBitSize(mTextureFormat, order);
            const u32 value =
                (*reinterpret_cast<const u32*>(pixel) << bit_offset) >> (32 - bit_size);
            out->e[order] = value;

            bit_offset += bit_size;
            if (bit_offset == 32) {
                pixel += 4;
                bit_offset = 0;
            }
        } else {
            out->e[i] = 0;
        }
    }
}

// NON_MATCHING: identical logic; the compiler lays the frame out differently, assigns the
// component and floating point registers differently and places the component dispatch jump
// tables differently.
void TextureDataImageAccessor::peek(sead::Vector4<f32>* out, s32 x, s32 y) const {
    sead::Vector4<u32> packed;
    peek(&packed, x, y);

    for (s32 i = 0; i < 4; ++i) {
        f32 value;
        if (static_cast<u32>(i) < TextureFormatInfo::getComponentNum(mTextureFormat)) {
            if (TextureFormatInfo::isFloat(mTextureFormat)) {
                switch (TextureFormatInfo::getComponentBitSize(mTextureFormat, i)) {
                case 10: {
                    const u32 raw = getPackedComponent(packed, i);
                    value =
                        fromBits(decodeUnsignedFloatBits((raw >> 5) & 0x1f, raw & 0x1f, 0x20, 18));
                    break;
                }
                case 11: {
                    const u32 raw = getPackedComponent(packed, i);
                    value =
                        fromBits(decodeUnsignedFloatBits((raw >> 6) & 0x1f, raw & 0x3f, 0x40, 17));
                    break;
                }
                case 16: {
                    const u32 raw = getPackedComponent(packed, i);
                    value = fromBits(
                        decodeUnsignedFloatBits((raw >> 10) & 0x1f, raw & 0x3ff, 0x400, 13) |
                        ((raw << 16) & 0x80000000));
                    break;
                }
                case 32:
                    value = fromBits(getPackedComponent(packed, i));
                    break;
                default:
                    // Deliberately leave this output component untouched for an unsupported bit
                    // size, as the original does.
                    continue;
                }
            } else {
                const bool normalized = TextureFormatInfo::isNormalized(mTextureFormat);
                const bool unsigned_format = TextureFormatInfo::isUnsigned(mTextureFormat);
                const u32 raw = getPackedComponent(packed, i);
                if (normalized) {
                    const u32 bit_size = TextureFormatInfo::getComponentBitSize(mTextureFormat, i);
                    if (unsigned_format) {
                        value = static_cast<f32>(raw) / (static_cast<f32>(1u << bit_size) - 1.0f);
                    } else {
                        value = sead::Mathf::max(
                            static_cast<f32>(raw) / (static_cast<f32>(1u << (bit_size - 1)) - 1.0f),
                            -1.0f);
                    }
                } else if (unsigned_format) {
                    value = static_cast<f32>(raw);
                } else {
                    value = static_cast<f32>(static_cast<s32>(raw));
                }
            }
        } else {
            value = TextureFormatInfo::getDefaultCompSel(mTextureFormat, i) == 1 ? 1.0f : 0.0f;
        }

        getOutputComponent(*out, i) = value;
    }
}

}  // namespace agl
