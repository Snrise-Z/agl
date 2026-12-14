#include "utility/aglMultiFilter.h"

#include "common/aglTextureData.h"

namespace agl::utl {

void MultiFilter::freeResultTexture() const {
    if (mResultTexture != nullptr) {
        mTextureCache.free(mResultTexture);
        mResultTexture = nullptr;
    }
    mTextureCache.end();
}

}  // namespace agl::utl
