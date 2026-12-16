#include "lght/aglLightPrePassLightMgr.h"

#include "KingSystem/Graphics/aglLightPrePass.h"

namespace agl::lght {

template class LightPrePassLightMgr<LightPrePass::PointLight, LightPrePass::Context,
                                    LightPrePass::CallbackArg>;
template class LightPrePassLightMgr<LightPrePass::ProjLight, LightPrePass::Context,
                                    LightPrePass::CallbackArg>;
template class LightPrePassLightMgr<LightPrePass::SpotLight, LightPrePass::Context,
                                    LightPrePass::CallbackArg>;

}  // namespace agl::lght
