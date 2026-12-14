#include "utility/aglPrimitiveTexture.h"

#include <cstring>

namespace agl::utl {

PrimitiveTexture::PrimitiveTexture() {
    memset(mTextureAddrs, 0, sizeof(mTextureAddrs));
}

SEAD_SINGLETON_DISPOSER_IMPL(PrimitiveTexture)

}  // namespace agl::utl
