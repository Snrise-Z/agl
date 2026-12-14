#include "KingSystem/Graphics/aglDebugTexturePage.h"

namespace agl::utl {

// NON_MATCHING: instruction scheduling differs; the same stores are performed, but the leading
// bookkeeping fields are written in a different order relative to the string setup.
DebugTexturePage::DebugTexturePage()
    : _28(0), _30(0), mSelf(this), _40(0), mName(""), _e0(), _178(), _210(0), _214(0), _218(0),
      _220(0), mEnable(true), _229(0), _22a(0), _22c(0), _230(0), _238(0) {}

void DebugTexturePage::setUp(u32, const sead::SafeString&, sead::Heap*) {}

}  // namespace agl::utl
