#include "common/aglTextureImage.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>
#include <thread/seadThread.h>
#include <time/seadTickSpan.h>
#include "common/aglShaderLocation.h"
#include "driver/aglNVNMgr.h"
#include "driver/aglNVNimage.h"

namespace agl {

// Change flags of mFlags. The image update is guarded by the highest bit.
enum Flag {
    cFlagMipLevel = 1 << 0,
    cFlagArraySlice = 1 << 1,
    cFlagTexture = 1 << 2,
    cFlagLock = 1 << 31,
};

TextureImage::TextureImage(u32 mip_level, u32 array_slice)
    : TextureData(), mFlags(0xff), mArraySlice(static_cast<u16>(array_slice)),
      mMipLevel(static_cast<u8>(mip_level)), mImage() {
    nvnTextureViewSetDefaults(&mTextureView);
}

void TextureImage::applyTextureData(const TextureData& texture, u32 mip_level, u32 array_slice) {
    memcpy(this, &texture, 0x57);
    driver::NVNtexture_& dst = mTexture;
    dst = texture.mTexture;
    mDebugLabel = texture.mDebugLabel;

    mFlags.fetchOr(cFlagTexture);
    if (mArraySlice != array_slice) {
        mFlags.fetchOr(cFlagArraySlice);
        mArraySlice = static_cast<u16>(array_slice);
    }
    if (mMipLevel != mip_level) {
        mFlags.fetchOr(cFlagMipLevel);
        mMipLevel = static_cast<u8>(mip_level);
    }
}

// NON_MATCHING: identical logic; the image and texture view addresses are recomputed instead of
// being kept in callee-saved registers, and the second texture reference update is scheduled in a
// different place, so the instruction order and the frame size differ.
bool TextureImage::activate(DrawContext* draw_context, const ShaderLocation& location) const {
    if (!location.isValid())
        return false;

    TextureImage* self = const_cast<TextureImage*>(this);

    const u32 flags = self->mFlags.fetchOr(cFlagLock);
    if (flags & 0x7fffffff) {
        if (flags & cFlagLock) {
            while (self->mFlags.load() & cFlagLock)
                sead::Thread::sleep(sead::TickSpan::makeFromMicroSeconds(1));
        } else {
            if (self->mSurface.mTextureType ==
                static_cast<u16>(TextureType::cTextureType_CubeMap_Array))
                nvnTextureViewSetTarget(&self->mTextureView, NVN_TEXTURE_TARGET_2D_ARRAY);
            nvnTextureViewSetLevels(&self->mTextureView, self->mMipLevel, 1);
            nvnTextureViewSetLayers(&self->mTextureView, self->mArraySlice, 0);
            self->updateNVNtextureView(&self->mTextureView);
            self->mTexture.setReference_();
            self->mImage.updateImageId(static_cast<s32>(self->mImageByteSize));
        }
    }
    self->mFlags.exchange(0);

    self->mTexture.setReference_();
    driver::NVNMgr::instance()->nvnCommandBufferBindImage(
        draw_context, self->mImage.getImageId(), location, static_cast<s32>(self->mImageByteSize));
    return true;
}

}  // namespace agl
