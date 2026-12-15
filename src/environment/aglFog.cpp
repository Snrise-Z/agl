#include "environment/aglFog.h"

namespace agl::env {

template EnvObj* EnvObj::TypeToID<Fog>::createInstance(sead::Heap*);

}  // namespace agl::env
