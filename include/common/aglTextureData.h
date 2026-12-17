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

class TextureDataSerializerTGA;
class TextureDataInitializerRAW;
class DrawContext;
class RenderTargetColor;
class RenderTargetDepth;

class TextureData {
    friend class g3d::TextureDataInitializerG3D;
    friend class g3d::TextureUtilG3D;
    friend class TextureDataSerializerTGA;
    friend class TextureDataInitializerRAW;
    friend class detail::PrivateResource;
    friend class RenderTargetColor;
    friend class RenderTargetDepth;
    friend class TextureImage;
    friend class TextureSampler;
    friend class driver::NVNMgr;
    friend class utl::PrimitiveTexture;

public:
    class CompressToWork {
    public:
        explicit CompressToWork(const TextureData&);

        void* _0;
        void* _8;
        void* _10;
        void* _18;
        u32 _20;
        void* _28;
        void* _30;
        u32 _38;
        void* _40;
        detail::Surface mSurface;
        driver::NVNtexture_ mTexture;
    };

    TextureData();
    ~TextureData() { mTexture.~NVNtexture_(); }

    /// Copies the whole texture description. The assignment operator is not generated implicitly
    /// because the NVN texture is a variant member of the anonymous union below.
    TextureData& operator=(const TextureData& other) {
        // Fields up to the NVN texture are trivial; the texture needs its own assignment so its
        // reference count is updated.
        memcpy(this, &other, 0x57);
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
    void initializeCubeMapArray(TextureFormat, u32, u32, u32, u32, TextureAttribute);
    void setImagePtr(GPUMemVoidAddr, u32);
    void setMipPtr(GPUMemVoidAddr);
    void setCompSel(TextureCompSel, TextureCompSel, TextureCompSel, TextureCompSel);
    void setCompSelDefault();
    void updateNVNtexture();
    void updateNVNtextureView(const NVNtextureView* texture_view);
    void setMipLevelNum_(s32, bool);
    s32 getMinHeight_() const;
    s32 getMinSlice_() const;

    u16 getWidth() const { return mSurface.mWidth; }
    u16 getHeight() const { return mSurface.mHeight; }
    void getTextureFormatName() const;
    u32 calcMipByteSize(u32) const;
    bool isCompressedFormat() const;
    bool isRenderTargetCompressAvailable() const;
    bool isDepthFormat() const {
        return static_cast<u32>(mTextureFormat) -
                   static_cast<u32>(TextureFormat::cTextureFormat_Depth_16) <
               4;
    }
    bool hasStencil() const;
    void invalidateCPUCache();
    void flushCPUCache() const;
    void setDebugLabel(const sead::SafeString& debug_label);
    sead::SafeString getDebugLabel() const;

    /// Compresses this texture into dst with the BC image filter.
    void compressTo(DrawContext* draw_context, const TextureData* dst, s32 array_slice,
                    s32 mip_level) const;

    /// Compresses every level shared with dst into dst with the high-quality BC image filter.
    void compressToAllHQ(DrawContext* draw_context, const TextureData* dst) const;

protected:
    GPUMemVoidAddr mImageAddr;  // 0x0
    GPUMemVoidAddr mMipAddr;    // 0x18
    detail::Surface mSurface;   // 0x30
    u16 mTextureFormat;         // 0x54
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
