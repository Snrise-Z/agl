#include "environment/aglLight.h"

#include "gsys/gsysPointLight.h"
#include "gsys/gsysSpotLight.h"

namespace agl::env {

template EnvObj* EnvObj::TypeToID<AmbientLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<DirectionalLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<HemisphereLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<PointLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<SpotLight>::createInstance(sead::Heap*);

}  // namespace agl::env
