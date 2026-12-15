#pragma once

#include "environment/aglEnvObj.h"

#include "KingSystem/Utils/Types.h"

namespace agl::env {

class Fog : public EnvObj {
public:
    Fog();
    ~Fog() override;

    void update() override;
    void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                   const sead::Matrix44f& mtx2, s32 index) const override;
    virtual s16 getTypeID() const;

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<f32> mStart;                 // 0x110
    agl::utl::Parameter<f32> mEnd;                   // 0x130
    agl::utl::Parameter<f32> mDamp;                  // 0x150
    agl::utl::Parameter<sead::Color4f> mColor;       // 0x170
    agl::utl::Parameter<sead::Vector3f> mDirection;  // 0x198
};
KSYS_CHECK_SIZE_NX150(Fog, 0x1c0);

}  // namespace agl::env
