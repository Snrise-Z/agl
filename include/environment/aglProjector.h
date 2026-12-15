#pragma once

#include "environment/aglEnvObj.h"

#include "KingSystem/Utils/Types.h"

namespace agl::env {

class Projector : public EnvObj {
public:
    enum ProjectionType {
        cProjectionType_Perspective = 0,
        cProjectionType_Ortho = 1,
    };

    Projector(ProjectionType type = cProjectionType_Perspective);
    ~Projector() override;

    void update() override;
    void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                   const sead::Matrix44f& mtx2, s32 index) const override;
    virtual s16 getTypeID() const;

    void updateViewMatrix();
    void updateProjectionMatrix();

    static const TypeInfo* sTypeInfo;

private:
    agl::utl::Parameter<s32> mProjType;            // 0x110
    agl::utl::Parameter<sead::Vector3f> mViewPos;  // 0x130
    agl::utl::Parameter<sead::Vector3f> mViewAt;   // 0x158
    agl::utl::Parameter<sead::Vector3f> mViewUp;   // 0x180
    agl::utl::Parameter<f32> mNear;                // 0x1a8
    agl::utl::Parameter<f32> mFar;                 // 0x1c8
    agl::utl::Parameter<f32> mAspect;              // 0x1e8
    agl::utl::Parameter<f32> mFovy;                // 0x208
    agl::utl::Parameter<f32> mHeight;              // 0x228
    // View/projection matrices built by updateViewMatrix/updateProjectionMatrix; not decompiled
    // yet.
    u8 _248[0xb0];  // 0x248
};
KSYS_CHECK_SIZE_NX150(Projector, 0x2f8);

}  // namespace agl::env
