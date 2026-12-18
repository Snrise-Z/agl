#include "effect/aglFxDecalAoObject.h"

#include <nvn/nvn.h>
#include <gfx/seadGraphicsContext.h>
#include <math/seadMatrix.h>

#include "common/aglDrawContext.h"
#include "common/aglGraphicsContextFields.h"

namespace agl::fx {

namespace {

/// The depth state a debug draw pass of the object uses. KeepDefault leaves the depth state of
/// the fresh context alone.
enum class DepthTest {
    KeepDefault,
    Enable,
    Disable,
};

/// Sets up the graphics state of one debug draw pass and applies it to the draw context.
inline void applyDebugDrawContext(agl::DrawContext* draw_context, DepthTest depth_test,
                                  bool enable_color_mask, bool cull_front) {
    sead::GraphicsContext context;
    if (depth_test != DepthTest::KeepDefault) {
        context.setDepthTestEnable(depth_test == DepthTest::Enable);
        context.setDepthWriteEnable(false);
    }
    context.setBlendEnable(0, true);
    if (enable_color_mask)
        context.setColorMask(context.getColorMask() | 0xf);
    if (cull_front) {
        GraphicsContextFields& fields = *reinterpret_cast<GraphicsContextFields*>(&context);
        fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_FRONT);
    }
    context.apply(draw_context);
}

}  // namespace

// The original computes the rotation matrix of the object once per debug pass while it sets up
// the graphics state of the passes; the matrix itself is never used, neither here nor in the
// original.
void DecalAoObject::drawDebug(agl::DrawContext* draw_context) const {
    sead::Vector3f angle;
    mMatrix.getRotation(angle);

    sead::Matrix33f rotation;

    rotation.makeR(angle);
    applyDebugDrawContext(draw_context, DepthTest::Enable, true, true);
    applyDebugDrawContext(draw_context, DepthTest::Enable, true, false);

    rotation.makeR(angle);
    applyDebugDrawContext(draw_context, DepthTest::Enable, true, true);
    applyDebugDrawContext(draw_context, DepthTest::Disable, false, false);
    applyDebugDrawContext(draw_context, DepthTest::KeepDefault, false, false);

    rotation.makeR(angle);
    applyDebugDrawContext(draw_context, DepthTest::Disable, false, false);
    applyDebugDrawContext(draw_context, DepthTest::KeepDefault, false, false);
}

}  // namespace agl::fx
