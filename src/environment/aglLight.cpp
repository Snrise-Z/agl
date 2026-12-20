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

// NON_MATCHING: apart from a redundant vtable pointer store the code is identical. Once mDirection
// is constructed the original writes its vtable pointer (a second, identical copy of the
// Parameter<sead::Vector3f> vtable that only exists in the original linked image) once more; this
// build has a single copy of that vtable and therefore emits a single store.
HemisphereLight::HemisphereLight()
    : mSkyColor(sead::Color4f(0.84f, 0.84f, 0.96f, 1.0f), "SkyColor", "スカイカラー", this),
      mGroundColor(sead::Color4f(0.47f, 0.35f, 0.25f, 1.0f), "GroundColor", "グラウンドカラー",
                   this),
      mIntensity(1.0f, "Intensity", "インテンシティ", "Min=0,Max=8", this),
      mDirection(sead::Vector3f::ey, "Direction", "方向", this) {}

HemisphereLight::~HemisphereLight() {
    mViewDirections.freeBuffer();
}

void HemisphereLight::initialize(s32 index, sead::Heap* heap) {
    mViewDirections.tryAllocBuffer(index, heap, 8);
}

void HemisphereLight::updateView(const ViewData& view, s32 index) {
    mViewDirections[index].setRotated(view.mViewMtx, mDirection.ref());
    mViewDirections[index].normalize();
}

void HemisphereLight::drawDebug(agl::DrawContext*, const sead::Matrix34f&, const sead::Matrix44f&,
                                s32) const {}

s32 HemisphereLight::getTypeID() const {
    return sTypeInfo->id;
}

const TypeInfo* HemisphereLight::sTypeInfo = nullptr;

}  // namespace agl::env
