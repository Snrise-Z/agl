#include "environment/aglLight.h"

#include "gsys/gsysPointLight.h"
#include "gsys/gsysSpotLight.h"

namespace agl::env {

template EnvObj* EnvObj::TypeToID<AmbientLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<DirectionalLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<HemisphereLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<PointLight>::createInstance(sead::Heap*);
template EnvObj* EnvObj::TypeToID<SpotLight>::createInstance(sead::Heap*);

AmbientLight::~AmbientLight() = default;

void AmbientLight::update() {}

void AmbientLight::drawDebug(agl::DrawContext*, const sead::Matrix34f&, const sead::Matrix44f&,
                             s32) const {}

s32 AmbientLight::getTypeID() const {
    return sTypeInfo->id;
}

const TypeInfo* AmbientLight::sTypeInfo = nullptr;

}  // namespace agl::env
