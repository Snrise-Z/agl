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

    /// The distance at which the fog starts and the distance at which it ends.
    f32 getStart() const { return mStart.ref(); }
    f32 getEnd() const { return mEnd.ref(); }
    /// The damping parameter of the fog.
    f32 getDamp() const { return mDamp.ref(); }
    /// The colour the scene is fogged towards.
    const sead::Color4f& getColor() const { return mColor.ref(); }
    /// The direction the height fog fades in along.
    const sead::Vector3f& getDirection() const { return mDirection.ref(); }

private:
    agl::utl::Parameter<f32> mStart;                 // 0x110
    agl::utl::Parameter<f32> mEnd;                   // 0x130
    agl::utl::Parameter<f32> mDamp;                  // 0x150
    agl::utl::Parameter<sead::Color4f> mColor;       // 0x170
    agl::utl::Parameter<sead::Vector3f> mDirection;  // 0x198
};
KSYS_CHECK_SIZE_NX150(Fog, 0x1c0);

}  // namespace agl::env
