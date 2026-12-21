#pragma once

#include <cstring>
#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <prim/seadSafeString.h>
#include "common/aglGPUCommon.hpp"
#include "common/aglGPUMemAddr.h"
#include "detail/aglSurface.h"
#include "driver/aglNVNtexture.h"

namespace agl {

namespace detail {
class PrivateResource;
}  // namespace detail

namespace driver {
class NVNMgr;
}  // namespace driver

namespace g3d {
class TextureDataInitializerG3D;
class TextureUtilG3D;
}  // namespace g3d

namespace utl {
class PrimitiveTexture;
}  // namespace utl

namespace fx {
class DecalAoMgr;
}  // namespace fx

namespace env {
class CubeMap;
}  // namespace env

namespace lght {
class LightMap;
class LocalLightMapObj;
class LocalReflection;
}  // namespace lght

class TextureDataSerializerTGA;
class TextureDataInitializerGTX;
class TextureDataInitializerRAW;
class DrawContext;
class RenderTargetColor;
class RenderTargetDepth;
template <typename Derived>
class RenderTarget;

class TextureData {
    friend class g3d::TextureDataInitializerG3D;
    friend class g3d::TextureUtilG3D;
    friend class TextureDataSerializerTGA;
    friend class TextureDataInitializerGTX;
    friend class TextureDataInitializerRAW;
    friend class detail::PrivateResource;
    friend class RenderTargetColor;
    friend class RenderTargetDepth;
    template <typename Derived>
    friend class RenderTarget;
    friend class TextureImage;
    friend class TextureSampler;
    friend class driver::NVNMgr;
    friend class utl::PrimitiveTexture;
    friend class lght::LightMap;
    friend class lght::LocalLightMapObj;
    friend class TextureTileConverter;
    friend class lght::LocalReflection;
    friend class fx::DecalAoMgr;
    friend class env::CubeMap;

public:
    /// The GPU objects a BC compression pass draws with. Defined in
    /// aglTextureDataCompressToWork.h, because the class cannot be complete while TextureData is.
    class CompressToWork;

    TextureData();
    /// Copies the whole texture description. The NVN texture is copied with its own copy
    /// constructor so its reference count is updated.
    TextureData(const TextureData& other)
        : mImageAddr(other.mImageAddr), mMipAddr(other.mMipAddr), mSurface(other.mSurface),
          mTextureFormat(other.mTextureFormat), mMipLevelNumMax(other.mMipLevelNumMax),
          mTexture(other.mTexture), mDebugLabel(other.mDebugLabel) {}
    ~TextureData() { mTexture.~NVNtexture_(); }

    /// Copies the whole texture description. The assignment operator is not generated implicitly
    /// because the NVN texture is a variant member of the anonymous union below.
    TextureData& operator=(const TextureData& other) {
        // Fields up to the NVN texture are trivial; the texture needs its own assignment so its
        // reference count is updated.
        memcpy(this, &other, cTrivialFieldSize);
        driver::NVNtexture_& texture = mTexture;
        texture = other.mTexture;
        mDebugLabel = other.mDebugLabel;
        return *this;
    }

    /// Releases the GPU memory block the image address refers to.
    void deleteGPUMemBlock() const {
        // The address is stored in the same layout as a GPUMemAddrBase, so the block is released
        // through that type.
        const GPUMemAddrBase image_addr = *reinterpret_cast<const GPUMemAddrBase*>(&mImageAddr);
        image_addr.deleteGPUMemBlock();
    }

    void initialize_(TextureType, TextureFormat, u32, u32, u32, u32, TextureAttribute,
                     MultiSampleType, bool);
    void initializeSize_(u32, u32, u32);
    void initializeCubeMapArray(TextureFormat format, u32 width, u32 height, u32 cube_map_num,
                                u32 mip_level_num, TextureAttribute attribute);
    /// Stores the GPU address of the image. Bit 0 of flags releases the NVN texture without
    /// building a new one, so the caller can install one itself.
    void setImagePtr(GPUMemVoidAddr image_addr, u32 flags);
    void setMipPtr(GPUMemVoidAddr);
    void shareImagePtr(const TextureData& other);
    void setCompSel(TextureCompSel, TextureCompSel, TextureCompSel, TextureCompSel);
    void setCompSelDefault();
    void updateNVNtexture();
    void updateNVNtextureView(const NVNtextureView* texture_view);
    void initializeNVNtextureBuilder(NVNtextureBuilder* builder) const;
    void forceChangeUNormToSRGB();
    void forceChangeSRGBToUNorm();
    void setMipLevelNum_(u32, bool);
    s32 getMinHeight_() const;
    s32 getMinSlice_() const;

    u16 getWidth() const { return mSurface.mWidth; }
    u16 getHeight() const { return mSurface.mHeight; }
    /// The depth of an array texture, or the number of slices of an array or cube map.
    u16 getDepth() const { return mSurface.mDepth; }
    u8 getMipLevelNum() const { return mSurface.mMipLevelNum; }
    MultiSampleType getMultiSampleType() const {
        return static_cast<MultiSampleType>(mSurface.mMultiSampleType);
    }
    /// The alignment the image has to be placed at when a GPU address is derived from its size.
    u32 getAlignment() const { return mSurface.mAlignment; }
    /// The byte size of the storage the image occupies.
    u32 getStorageSize() const { return mSurface.mStorageSize; }
    /// The GPU address of the image, used to read small buffers back to the CPU.
    GPUMemVoidAddr getImageAddr() const { return mImageAddr; }
    TextureFormat getTextureFormat() const { return static_cast<TextureFormat>(mTextureFormat); }
    TextureType getTextureType() const { return static_cast<TextureType>(mSurface.mTextureType); }
    void getTextureFormatName() const;
    u32 calcMipByteSize(u32) const;
    bool isCompressedFormat() const;
    bool isRenderTargetCompressAvailable() const;
    bool isDepthFormat() const;
    bool hasStencil() const;
    void invalidateCPUCache() const;
    void flushCPUCache() const;
    void setDebugLabel(const sead::SafeString& debug_label);
    sead::SafeString getDebugLabel() const;

    /// Generates the mip levels below the first one by drawing each level from the one above it.
    void generateMipMap(DrawContext* draw_context) const;

    /// Tells the GPU that the image was written from the CPU.
    void invalidateGPUWriteCache(DrawContext* draw_context) const;

    /// Copies one array slice of one mip level of this texture into dst.
    void copyTo(DrawContext* draw_context, const TextureData* dst, s32 array_slice,
                s32 mip_level) const;

    /// Copies the given slice and mip level of this texture into the given slice and mip level of
    /// dst.
    void copyTo(DrawContext* draw_context, const TextureData* dst, s32 dst_array_slice,
                s32 dst_mip_level, s32 array_slice, s32 mip_level) const;

    /// Compresses this texture into dst with the BC image filter.
    void compressTo(DrawContext* draw_context, const TextureData* dst, s32 array_slice,
                    s32 mip_level) const;

    /// Compresses every mip level and array slice shared with dst into dst with the BC image
    /// filter.
    void compressToAll(DrawContext* draw_context, const TextureData* dst) const;

    /// Compresses every mip level and array slice shared with dst into dst with the high-quality BC
    /// image filter.
    void compressToAllHQ(DrawContext* draw_context, const TextureData* dst) const;

    /// Compresses the given number of array slices, starting at the given slice and mip level of
    /// each texture, into dst with the BC image filter.
    void compressToForce(DrawContext* draw_context, const TextureData* dst, s32 slice_num,
                         s32 mip_level_num, s32 dst_array_slice, s32 dst_mip_level,
                         s32 src_array_slice, s32 src_mip_level) const;

    /// Draws one compression pass with the GPU objects prepared in work.
    void compressTo_(DrawContext* draw_context, const CompressToWork& work,
                     bool high_quality) const;

protected:
    /// Byte size of the members that precede the NVN texture, all of which can be copied onto
    /// another texture description with memcpy.
    static constexpr size_t cTrivialFieldSize = 0x57;

    GPUMemVoidAddr mImageAddr;  // 0x0
    GPUMemVoidAddr mMipAddr;    // 0x18
    detail::Surface mSurface;   // 0x30
    u16 mTextureFormat;         // 0x54
    u8 mMipLevelNumMax;         // 0x56, number of mip levels the image size allows
    // The texture owns this storage; mImageByteSize is the same bytes seen as the NVN texture id,
    // under the name the rest of agl refers to them by.
    union {
        driver::NVNtexture_ mTexture;  // 0x58
        struct {
            u8 _58[0x118 - 0x58];
            u32 mImageByteSize;  // 0x118
        };
    };
    const char* mDebugLabel;  // 0x120, "agl::TextureData string"
};

}  // namespace agl
