#pragma once

#include <container/seadBuffer.h>

#include "environment/aglEnvObj.h"

#include "KingSystem/Utils/Types.h"

namespace agl::env {

class AmbientLight : public EnvObj {
public:
    SEAD_RTTI_OVERRIDE(AmbientLight, EnvObj)

    AmbientLight()
        : mColor(sead::Color4f::cBlack, "Color", "アンビエントカラ―", this),
          mIntensity(1.0f, "Intensity", "インテンシティ", "Min=0,Max=8", this) {}

    ~AmbientLight() override;

    void update() override;
    void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                   const sead::Matrix44f& mtx2, s32 index) const override;
    virtual s32 getTypeID() const;

    /// The ambient colour the light contributes.
    const sead::Color4f& getColor() const { return mColor.ref(); }
    /// The scale applied to the colour.
    f32 getIntensity() const { return mIntensity.ref(); }

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<sead::Color4f> mColor;  // 0x110
    agl::utl::Parameter<f32> mIntensity;        // 0x138
};
KSYS_CHECK_SIZE_NX150(AmbientLight, 0x158);

class DirectionalLight : public EnvObj {
public:
    SEAD_RTTI_OVERRIDE(DirectionalLight, EnvObj)

    DirectionalLight();
    ~DirectionalLight() override;

    void update() override;
    void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                   const sead::Matrix44f& mtx2, s32 index) const override;
    virtual s32 getTypeID() const;

    /// The direction the light shines from, before it is converted to the per-view directions.
    const sead::Vector3f& getDirection() const { return mDirection.ref(); }
    /// The diffuse colour the light contributes.
    const sead::Color4f& getDiffuseColor() const { return mDiffuseColor.ref(); }
    /// The specular colour the light contributes.
    const sead::Color4f& getSpecularColor() const { return mSpecularColor.ref(); }
    /// The colour of the light coming from behind the subject.
    const sead::Color4f& getBacksideColor() const { return mBacksideColor.ref(); }
    /// The scale applied to the colours.
    f32 getIntensity() const { return mIntensity.ref(); }
    /// The normalized light direction built for the given view.
    const sead::Vector3f& getViewDirection(s32 view_index) const {
        return mViewDirections[view_index];
    }
    /// The normalized back side direction built for the given view.
    const sead::Vector3f& getBacksideDirection(s32 view_index) const {
        return mBacksideDirections[view_index];
    }

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<sead::Color4f> mDiffuseColor;   // 0x110
    agl::utl::Parameter<sead::Color4f> mSpecularColor;  // 0x138
    agl::utl::Parameter<sead::Color4f> mBacksideColor;  // 0x160
    agl::utl::Parameter<f32> mIntensity;                // 0x188
    agl::utl::Parameter<sead::Vector3f> mDirection;     // 0x1a8
    agl::utl::Parameter<bool> mViewCoordinate;          // 0x1d0

public:
    /// The normalized direction and back side direction of the light, one entry per view; both are
    /// built by updateView.
    sead::Buffer<sead::Vector3f> mViewDirections;      // 0x1f0
    sead::Buffer<sead::Vector3f> mBacksideDirections;  // 0x200

private:
    /// Values derived from the per-view directions whose layout is not established yet.
    u8 _210[0x48];  // 0x210
};
KSYS_CHECK_SIZE_NX150(DirectionalLight, 0x258);

static_assert(offsetof(DirectionalLight, mViewDirections) == 0x1f0,
              "DirectionalLight::mViewDirections offset mismatch");
static_assert(offsetof(DirectionalLight, mBacksideDirections) == 0x200,
              "DirectionalLight::mBacksideDirections offset mismatch");

class HemisphereLight : public EnvObj {
public:
    SEAD_RTTI_OVERRIDE(HemisphereLight, EnvObj)

    HemisphereLight();
    ~HemisphereLight() override;

    void initialize(s32 index, sead::Heap* heap) override;
    void updateView(const ViewData& view, s32 index) override;
    void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                   const sead::Matrix44f& mtx2, s32 index) const override;
    virtual s32 getTypeID() const;

    /// The sky colour the light contributes.
    const sead::Color4f& getSkyColor() const { return mSkyColor.ref(); }
    /// The ground colour the light contributes.
    const sead::Color4f& getGroundColor() const { return mGroundColor.ref(); }
    /// The scale applied to the colours.
    f32 getIntensity() const { return mIntensity.ref(); }
    /// The direction the light comes from, before it is converted to the per-view direction.
    const sead::Vector3f& getDirection() const { return mDirection.ref(); }
    /// The normalized light direction built for the given view.
    const sead::Vector3f& getViewDirection(s32 view_index) const {
        return mViewDirections[view_index];
    }

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<sead::Color4f> mSkyColor;     // 0x110
    agl::utl::Parameter<sead::Color4f> mGroundColor;  // 0x138
    agl::utl::Parameter<f32> mIntensity;              // 0x160
    agl::utl::Parameter<sead::Vector3f> mDirection;   // 0x180

public:
    /// The normalized direction of the light, one entry per view; built by updateView.
    sead::Buffer<sead::Vector3f> mViewDirections;  // 0x1a8
};
KSYS_CHECK_SIZE_NX150(HemisphereLight, 0x1b8);

static_assert(offsetof(HemisphereLight, mViewDirections) == 0x1a8,
              "HemisphereLight::mViewDirections offset mismatch");

}  // namespace agl::env
