#include "KingSystem/Graphics/aglLightPrePass.h"

#include "lght/aglLightPrePassLightMgrBase.h"

namespace agl::lght {

void LightPrePass::setUserLightMgr(
    s32 index, agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* light_mgr) {
    mUserLightMgrs[index] = light_mgr;
}

void LightPrePass::updateGPU() const {
    mPointLightMgr->updateGPU();
    mSpotLightMgr->updateGPU();
    mProjLightMgr->updateGPU();

    const agl::lght::LightPrePassLightMgrBase<Context, CallbackArg>* const* light_mgrs =
        mUserLightMgrs.getBufferPtr();
    const u32 num = static_cast<u32>(mUserLightMgrs.size());
    for (u32 i = 0; i != num; ++i) {
        if (light_mgrs[i])
            light_mgrs[i]->updateGPU();
    }
}

}  // namespace agl::lght
