#include "g3d/aglResTextureDataEx.h"

#include <cstring>

namespace agl::g3d {

ResTextureDataEx::ResTextureDataEx() {
    std::memset(&mData, 0, sizeof(mData));
    mData.pTexture.Set(&mTexture);
    mData.pTextureView.Set(&mTextureView);
    mTextureView.ToData()->userPtr = &mData;
}

ResTextureDataEx::~ResTextureDataEx() {
    mTextureView.ToData()->userPtr = nullptr;
}

}  // namespace agl::g3d
