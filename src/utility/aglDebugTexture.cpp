#include "utility/aglDebugTexture.h"

#include <common/aglTextureData.h>
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::utl {

DebugTexture::DebugTexture()
    : mListNode(), mSelf(this), mOwnerList(nullptr), mName(""), mTextureData(nullptr), _68(0),
      _6c(0), _70(nullptr), _78(0xff), mIsAllocated(false) {}

DebugTexture::~DebugTexture() {
    if (!mTextureData)
        return;

    if (mIsAllocated)
        DynamicTextureAllocator::instance()->free(mTextureData);

    mIsAllocated = false;
    mTextureData = nullptr;
}

}  // namespace agl::utl
