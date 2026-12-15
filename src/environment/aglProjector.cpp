#include "environment/aglProjector.h"

namespace agl::env {

template EnvObj* EnvObj::TypeToID<Projector>::createInstance(sead::Heap*);

}  // namespace agl::env
