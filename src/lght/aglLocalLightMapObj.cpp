#include "lght/aglLocalLightMapObj.h"

namespace agl::lght {

LocalLightMapObj::CreateArg::CreateArg() : mLightMapSize(0x20), mMipLevelNum(0) {}

LocalLightMapObj::CreateArg::~CreateArg() = default;

}  // namespace agl::lght
