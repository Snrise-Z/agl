#include "KingSystem/Graphics/aglLightMapMgr.h"

namespace agl::lght {

LightMapMgr::CreateArg::CreateArg()
    : mNumViews(1), mLightMapSizeSphere(0x30), mLightMapCube(0x20), mLightMapTotalNum(0),
      mMaxLightMapObjNum(1) {}

LightMapMgr::CreateArg::~CreateArg() = default;

}  // namespace agl::lght
