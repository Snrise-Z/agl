#include "KingSystem/Graphics/aglTextureSampler.h"

#include <cstring>
#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>

#include "common/aglShaderLocation.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "driver/aglNVNMgr.h"
#include "driver/aglNVNsamplerObject.h"
#include "utility/aglPrimitiveTexture.h"

namespace agl {

TextureSampler::TextureSampler()
    : mDirtyFlags(0xff), mCompSelDirty(0x20), mDebugLabel("agl::TextureSampler") {
    // Default to the one-pixel black 2D texture while no texture has been set.
    if (utl::PrimitiveTexture* primitive_texture = utl::PrimitiveTexture::instance()) {
        mTextureData = primitive_texture->getTextureSampler(2)->mTextureData;
        setDirtyFlag(1);
    }
}

TextureSampler::TextureSampler(const TextureData& texture_data)
    : mDirtyFlags(0xff), mCompSelDirty(0x20), mDebugLabel("agl::TextureSampler(copy)") {
    mTextureData = texture_data;
    setDirtyFlag(1);
}

void TextureSampler::applyTextureData(const TextureData& texture_data) {
    mTextureData = texture_data;
    setDirtyFlag(1);
}

bool TextureSampler::activate(agl::DrawContext* draw_context, const agl::ShaderLocation& location,
                              int, bool) const {
    if (!location.isValid())
        return false;

    update();

    driver::NVNMgr::instance()->nvnCommandBufferBindTexture(
        draw_context, mSampler.getTextureHandle(), location, mTextureData.mImageByteSize);
    return true;
}

void TextureSampler::initRegs_(u32 flags) const {
    const bool update_texture_id = (flags & 1) != 0;
    bool update = update_texture_id;

    if ((flags & 0x3e) != 0) {
        NVNsamplerBuilder builder = {};
        nvnSamplerBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
        nvnSamplerBuilderSetDefaults(&builder);
        nvnSamplerBuilderSetMinMagFilter(
            &builder,
            static_cast<NVNminFilter>(mSamplerObject.mMipFilter * 2 + mSamplerObject.mMinFilter),
            static_cast<NVNmagFilter>(mSamplerObject.mMagFilter));
        nvnSamplerBuilderSetWrapMode(&builder, static_cast<NVNwrapMode>(mSamplerObject.mWrapModeS),
                                     static_cast<NVNwrapMode>(mSamplerObject.mWrapModeT),
                                     static_cast<NVNwrapMode>(mSamplerObject.mWrapModeR));
        nvnSamplerBuilderSetLodClamp(&builder, mSamplerObject.mLodClampMin,
                                     mSamplerObject.mLodClampMax);
        nvnSamplerBuilderSetLodBias(&builder, mSamplerObject.mLodBias);
        nvnSamplerBuilderSetCompare(&builder, static_cast<NVNcompareMode>((mCompSelDirty >> 2) & 1),
                                    static_cast<NVNcompareFunc>(mSamplerObject.mCompareFunc));
        nvnSamplerBuilderSetBorderColor(&builder, mSamplerObject.mBorderColor);
        nvnSamplerBuilderSetMaxAnisotropy(&builder,
                                          static_cast<f32>(mSamplerObject.mMaxAnisotropy));
        nvnSamplerBuilderSetReductionFilter(&builder, NVN_SAMPLER_REDUCTION_AVERAGE);

        driver::NVNsamplerObject sampler = {};
        nvnSamplerInitialize(&sampler.mSampler, &builder);
        update |= mSampler.registerSampler(sampler.mSampler, mDebugLabel);
        nvnSamplerFinalize(&sampler.mSampler);
    }

    if (update_texture_id) {
        if ((mCompSelDirty & 2) != 0) {
            NVNtextureView view;
            nvnTextureViewSetDefaults(&view);
            nvnTextureViewSetSwizzle(&view, static_cast<NVNtextureSwizzle>(mCompSel.mCompSel0),
                                     static_cast<NVNtextureSwizzle>(mCompSel.mCompSel1),
                                     static_cast<NVNtextureSwizzle>(mCompSel.mCompSel2),
                                     static_cast<NVNtextureSwizzle>(mCompSel.mCompSel3));
            mTextureData.updateNVNtextureView(&view);
            mCompSelDirty |= 0x40;
        } else if ((mCompSelDirty & 0x40) != 0) {
            mTextureData.updateNVNtexture();
            mCompSelDirty &= ~0x40;
        }
    }

    if (update)
        mSampler.updateTextureId(static_cast<s32>(mTextureData.mImageByteSize));
}

}  // namespace agl
