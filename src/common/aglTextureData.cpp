#include "common/aglTextureData.h"

namespace agl {

u16 TextureData::getMinHeight_() const {
    if (mSurface.mTextureType != u16(TextureType::cTextureType_CubeMap))
        return 1;

    return mSurface.mHeight;
}

}  // namespace agl
