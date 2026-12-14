#include "utility/aglMultiFilter.h"

#include "common/aglTextureData.h"

namespace agl::utl {

void MultiFilter::setUseTextureAlpha(bool use_texture_alpha) {
    mAlphaCompSel =
        use_texture_alpha ? TextureCompSel::cTextureCompSel_A : TextureCompSel::cTextureCompSel_One;
}

void MultiFilter::freeResultTexture() const {
    if (mResultTexture != nullptr) {
        mTextureCache.free(mResultTexture);
        mResultTexture = nullptr;
    }
    mTextureCache.end();
}

}  // namespace agl::utl
