#include "common/aglTextureData.h"

namespace agl {

s32 TextureData::getMinHeight_() const {
    if (mSurface.mTextureType != u16(TextureType::cTextureType_CubeMap))
        return 1;

    return mSurface.mHeight;
}

void TextureData::updateNVNtexture() {
    NVNmemoryPool* pool = static_cast<NVNmemoryPool*>(mImageAddr.mMemoryPool);
    if (pool == nullptr)
        return;

    const u32 offset = mImageAddr.mAlignmentAddr;
    NVNtextureBuilder builder;
    NVNtexture texture;
    memset(&texture, 0, sizeof(texture));
    mSurface.setupNVNtextureBuilder(&builder);
    nvnTextureBuilderSetStorage(&builder, pool, offset);
    nvnTextureInitialize(&texture, &builder);
    if (!mTexture.registerTexture(&texture, nullptr, mDebugLabel, true))
        nvnTextureFinalize(&texture);
}

// NON_MATCHING: register allocation, instruction scheduling and stack frame layout only; the
// component selections are packed into the same word and stored at the same offset.
void TextureData::setCompSel(TextureCompSel comp_sel0, TextureCompSel comp_sel1,
                             TextureCompSel comp_sel2, TextureCompSel comp_sel3) {
    detail::CompSel comp_sel;
    comp_sel.mCompSel0 = static_cast<u8>(comp_sel0);
    comp_sel.mCompSel1 = static_cast<u8>(comp_sel1);
    comp_sel.mCompSel2 = static_cast<u8>(comp_sel2);
    comp_sel.mCompSel3 = static_cast<u8>(comp_sel3);
    mSurface.mCompSel = comp_sel;
    updateNVNtexture();
}

void TextureData::setDebugLabel(const sead::SafeString& debug_label) {
    mDebugLabel = debug_label.cstr();
}

sead::SafeString TextureData::getDebugLabel() const {
    return sead::SafeString(mDebugLabel);
}

}  // namespace agl
