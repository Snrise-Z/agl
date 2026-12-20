#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadCamera.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include <prim/seadDelegate.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

namespace agl::lght {

/// The horizontal planar reflection of the scene. Every view gets its own context, which renders
/// the mirrored scene into a colour and depth buffer and exposes the resulting sampler to the
/// renderer. The game draws the reflected models through a callback while the depth buffer is
/// bound.
class PlanarReflection : public agl::utl::IParameterIO, public sead::hostio::Node {
public:
    /// Passed to the callback that draws the reflected models.
    struct CallbackArg {
        /// The view the reflection is rendered for.
        s32 mViewIndex;  // 0x00
        /// The draw context the models are drawn with.
        agl::DrawContext* mDrawContext;  // 0x08
    };

    /// The buffers, render targets and camera of one reflection.
    class Context {
    public:
        /// The allocated reflection colour buffer; released when it is no longer used.
        TextureData* mColorTexture;  // 0x00
        /// The allocated reflection depth buffer; the callback draws the models with it.
        TextureData* mDepthTexture;            // 0x08
        RenderTargetColor mRenderTargetColor;  // 0x10
        RenderTargetDepth mRenderTargetDepth;  // 0x188
        RenderBuffer mRenderBuffer;            // 0x300
        /// The sampler the renderer reads the reflection with.
        TextureSampler mSampler;  // 0x368
        /// The view matrix of the game camera the mirrored camera is built from.
        sead::Matrix34f mViewMatrix;  // 0x4d8
        sead::DirectCamera mCamera;   // 0x508
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x570);

    PlanarReflection();
    ~PlanarReflection() override;

    /// Binds the callback that draws the reflected models. The delegate is constructed inside the
    /// reflection so the owner must outlive it.
    template <typename T>
    void setCallback(const T* instance, void (T::*method)(const CallbackArg&) const) {
        // The delegate stores a pointer to a member function of the unqualified class and casts
        // the const away when it invokes the callback.
        mpCallback = new (mCallbackStorage) sead::Delegate1<const T, const CallbackArg&>(
            instance, reinterpret_cast<void (T::*)(const CallbackArg&)>(method));
    }

    /// Creates the context of every view and the debug texture page.
    void initialize(s32 view_num, sead::Heap* heap);
    /// Builds the mirrored camera of a view out of the view matrix of \a camera.
    void calcView(s32 view_index, const sead::Camera& camera);
    /// Renders the reflection of a view.
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer);
    /// Releases the reflection colour buffer of a view.
    void release(s32 view_index);

private:
    sead::Buffer<Context> mContexts;  // 0x1d8
    /// Bit 0 aligns the reflection buffers and gives the depth buffer a HiZ buffer.
    u32 mFlags;  // 0x1e8
    /// Uninitialized storage for the delegate setCallback binds; mpCallback points inside it.
    u8 mCallbackStorage[0x24];  // 0x1ec
    /// Draws the reflected models; the game binds it while the reflection is rendered.
    sead::IDelegate1<CallbackArg const&>* mpCallback;  // 0x210
    agl::utl::IParameterObj mParam;                    // 0x218
    /// The start of the range the reflection is rendered for.
    agl::utl::Parameter<f32> mStart;  // 0x248
    /// The end of the range the reflection is rendered for.
    agl::utl::Parameter<f32> mEnd;                    // 0x268
    agl::utl::Parameter<s32> mBlurType;               // 0x288
    agl::utl::Parameter<s32> mBlurNum;                // 0x2a8
    agl::utl::Parameter<sead::Vector2f> mBlurKernel;  // 0x2c8
    /// The colour the reflection buffer is cleared with.
    agl::utl::Parameter<sead::Color4f> mColor;         // 0x2e8
    agl::utl::Parameter<sead::Vector2f> mScale;        // 0x310
    agl::utl::Parameter<sead::Vector2f> mScaleReduce;  // 0x330
    agl::utl::DebugTexturePage mDebugTexturePage;      // 0x350
    /// The normal of the reflection plane; only the vertical one is used.
    agl::utl::Parameter<sead::Vector3f> mDir;  // 0x590
    /// The height of the reflection plane.
    agl::utl::Parameter<f32> mHeight;  // 0x5b8
};
KSYS_CHECK_SIZE_NX150(PlanarReflection, 0x5d8);

}  // namespace agl::lght
