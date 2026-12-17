#include "detail/aglSurface.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "common/aglTextureFormatInfo.h"
#include "detail/aglTextureDataUtil.h"
#include "driver/aglNVNMgr.h"

namespace agl::detail {

void Surface::initialize(TextureType texture_type, TextureFormat format, u32 mip_level_num,
                         TextureAttribute attribute, MultiSampleType multi_sample_type) {
    mCompSel.mCompSel0 = TextureFormatInfo::getDefaultCompSel(format, 0);
    mCompSel.mCompSel1 = TextureFormatInfo::getDefaultCompSel(format, 1);
    mCompSel.mCompSel2 = TextureFormatInfo::getDefaultCompSel(format, 2);
    mCompSel.mCompSel3 = TextureFormatInfo::getDefaultCompSel(format, 3);
    mAttribute = static_cast<u8>(attribute);
    mPixelByteSize = TextureFormatInfo::getPixelByteSize(format);
    mTextureType = static_cast<u16>(texture_type);
    mDriverFormat = TextureDataUtil::convFormatAGLToDriver(format);
    mMultiSampleType = static_cast<u8>(multi_sample_type);
    mMipLevelNum = mip_level_num;
}

void Surface::initializeSize(u32 width, u32 height, u32 depth) {
    mWidth = width;
    mHeight = height;
    mDepth = depth;
}

void Surface::setupNVNtextureBuilder(NVNtextureBuilder* builder) const {
    nvnTextureBuilderSetDevice(builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
    nvnTextureBuilderSetDefaults(builder);

    NVNtextureTarget target = static_cast<NVNtextureTarget>(mTextureType);
    // A cube map array holding more than one cube map has to be created as a cube map array.
    if (mTextureType == static_cast<u16>(TextureType::cTextureType_CubeMap_Array) && mDepth > 6)
        target = NVN_TEXTURE_TARGET_CUBEMAP_ARRAY;
    const NVNformat driver_format = static_cast<NVNformat>(mDriverFormat);
    nvnTextureBuilderSetTarget(builder, target);

    nvnTextureBuilderSetWidth(builder, mWidth);
    nvnTextureBuilderSetHeight(builder, mHeight);
    nvnTextureBuilderSetDepth(builder, mDepth);
    nvnTextureBuilderSetLevels(builder, mMipLevelNum);
    nvnTextureBuilderSetFormat(builder, driver_format);
    nvnTextureBuilderSetSwizzle(builder, static_cast<NVNtextureSwizzle>(mCompSel.mCompSel0),
                                static_cast<NVNtextureSwizzle>(mCompSel.mCompSel1),
                                static_cast<NVNtextureSwizzle>(mCompSel.mCompSel2),
                                static_cast<NVNtextureSwizzle>(mCompSel.mCompSel3));
    nvnTextureBuilderSetSamples(builder, mMultiSampleType);
    nvnTextureBuilderSetDepthStencilMode(builder, NVN_TEXTURE_DEPTH_STENCIL_MODE_DEPTH);

    u32 flags = 0;
    if (mAttribute & 1) {
        nvnTextureBuilderSetStride(builder, mRowPitch);
        flags |= NVN_TEXTURE_FLAGS_LINEAR_RENDER_TARGET;
    }
    flags |=
        driver::NVNMgr::instance()->getTextureFlags(mAttribute & 2, mAttribute & 4, driver_format);
    nvnTextureBuilderSetFlags(builder, flags);
}

}  // namespace agl::detail
