#include "common/aglRenderTarget.h"

#include "common/aglTextureEnum.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "driver/aglNVNMgr.h"

namespace agl {

RenderTargetColor::RenderTargetColor() {}

RenderTargetColor::RenderTargetColor(const TextureData& texture, u32 mip_level, u32 array_slice)
    : RenderTarget<RenderTargetColor>(mip_level, array_slice) {
    applyTextureData(texture);
}

RenderTargetColor::~RenderTargetColor() {}

RenderTargetDepth::RenderTargetDepth() {}

RenderTargetDepth::RenderTargetDepth(const TextureData& texture, u32 mip_level, u32 array_slice)
    : RenderTarget<RenderTargetDepth>(mip_level, array_slice) {
    applyTextureData(texture);
}

RenderTargetDepth::~RenderTargetDepth() {}

void RenderTargetColor::onApplyTextureData_() {
    // Bit 0 of mFlags2 marks the surface as a 2D array texture.
    const bool is_array =
        mSurface.mTextureType == static_cast<u16>(TextureType::cTextureType_2D_Array);
    mFlags2 = is_array ? (mFlags2 | 1) : (mFlags2 & ~1);
}

void RenderTargetDepth::onApplyTextureData_() {
    int zcull_save_restore_alignment;
    nvnDeviceGetInteger(driver::GraphicsDriverMgr::instance()->getNVNDevice(),
                        NVN_DEVICE_INFO_ZCULL_SAVE_RESTORE_ALIGNMENT,
                        &zcull_save_restore_alignment);
    mZCullSaveRestoreAlignment = static_cast<u32>(zcull_save_restore_alignment);

    if (mImageAddr.isValid()) {
        mZCullStorageSize = static_cast<u32>(
            nvnTextureGetZCullStorageSize(reinterpret_cast<const NVNtexture*>(&mTexture)));
    } else {
        NVNtextureBuilder builder;
        initializeNVNtextureBuilder(&builder);
        mZCullStorageSize = static_cast<u32>(nvnTextureBuilderGetZCullStorageSize(&builder));
    }
}

void RenderTargetColor::initRegs_(u32) const {
    nvnTextureViewSetLevels(&mTextureView, mMipLevel, 1);
    nvnTextureViewSetLayers(&mTextureView, mArraySlice, 1);
}

void RenderTargetDepth::initRegs_(u32) const {
    nvnTextureViewSetLevels(&mTextureView, mMipLevel, 0);
    nvnTextureViewSetLayers(&mTextureView, mArraySlice, 1);
}

void RenderTargetColor::invalidateGPUCache(DrawContext* draw_context) const {
    driver::NVNMgr::instance()->invalidateGPUCacheColor(draw_context, mImageByteSize);
}

void RenderTargetDepth::invalidateGPUCache(DrawContext* draw_context) const {
    driver::NVNMgr::instance()->invalidateGPUCacheDepth(draw_context, mImageByteSize);
}

// The auxiliary buffer of a color target is used as it is, so there is nothing to expand.
void RenderTargetColor::expandAuxBuffer(DrawContext*) const {}

// The hierarchical Z buffer is used as it is, so there is nothing to expand.
void RenderTargetDepth::expandHiZBuffer(DrawContext*) const {}

// Every array slice of the hierarchical Z buffer is used as it is, so there is nothing to expand.
void RenderTargetDepth::expandHiZBufferAllSlice(DrawContext*) const {}

}  // namespace agl
