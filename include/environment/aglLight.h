#pragma once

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

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<sead::Color4f> mDiffuseColor;   // 0x110
    agl::utl::Parameter<sead::Color4f> mSpecularColor;  // 0x138
    agl::utl::Parameter<sead::Color4f> mBacksideColor;  // 0x160
    agl::utl::Parameter<f32> mIntensity;                // 0x188
    agl::utl::Parameter<sead::Vector3f> mDirection;     // 0x1a8
    agl::utl::Parameter<bool> mViewCoordinate;          // 0x1d0
    // Values derived from mDirection by the constructor; not decompiled yet.
    u8 _1f0[0x68];  // 0x1f0
};
KSYS_CHECK_SIZE_NX150(DirectionalLight, 0x258);

class HemisphereLight : public EnvObj {
public:
    HemisphereLight();
    ~HemisphereLight() override;

    void update() override;
    void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                   const sead::Matrix44f& mtx2, s32 index) const override;
    virtual s32 getTypeID() const;

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<sead::Color4f> mSkyColor;     // 0x110
    agl::utl::Parameter<sead::Color4f> mGroundColor;  // 0x138
    agl::utl::Parameter<f32> mIntensity;              // 0x160
    agl::utl::Parameter<sead::Vector3f> mDirection;   // 0x180
    // Values derived from mDirection by the constructor; not decompiled yet.
    u8 _1a8[0x10];  // 0x1a8
};
KSYS_CHECK_SIZE_NX150(HemisphereLight, 0x1b8);

}  // namespace agl::env
