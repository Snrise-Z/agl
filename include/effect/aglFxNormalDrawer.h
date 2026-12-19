#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class TextureData;

namespace fx {

/// Turns a height texture into a normal texture and clears the buffers it renders into. Each
/// context owns the render buffer, the render targets and the samplers of one view.
class NormalDrawer : public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// The buffer resolution the normal buffer is allocated at.
    enum cResolutionMode {
        cResolutionMode_Full = 0,
        cResolutionMode_Half = 1,
        cResolutionMode_Quarter = 2,
    };

    /// The render targets, samplers and textures of one draw context.
    class Context {
    public:
        /// The uniform block the height-to-normal pass reads its parameters from.
        /* 0x000 */ UniformBlock mUniformBlock;
        /// The input sampler, the normal buffer's sampler and the height sampler.
        /* 0x078 */ TextureSampler mSamplers[3];
        /// The height texture the height-to-normal pass samples; null until it is created.
        /* 0x4c8 */ TextureData* mHeightTextureData;
        /// The normal texture the height-to-normal pass renders into.
        /* 0x4d0 */ TextureData* mNormalTextureData;
        /// The texture the render target currently points at.
        /* 0x4d8 */ TextureData* mTextureData;
        /* 0x4e0 */ RenderBuffer mRenderBuffer;
        /* 0x548 */ RenderTargetColor mRenderTargetColor;
        /* 0x6c0 */ RenderTargetDepth mRenderTargetDepth;
        /// Whether the normal buffer of mNormalTextureData has been created.
        /* 0x838 */ bool mIsBufferCreated;
        /// Set whenever the dynamic normal texture is released.
        /* 0x839 */ bool mIsTextureReleased;
        /// The flag of the resolution mode the normal buffer was created at; -1 until the first
        /// pre-draw.
        /* 0x83c */ s32 mResolutionFlags;

        /// The sampler the normal buffer is read with.
        const agl::TextureSampler& getNormalSampler() const { return mSamplers[1]; }
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x840);

    NormalDrawer();
    ~NormalDrawer() override;

    void initialize(s32 num, sead::Heap* heap);

    /// The buffer resolution the normal buffer is allocated at.
    cResolutionMode getResolutionMode() const {
        return static_cast<cResolutionMode>(mResolutionMode.ref());
    }

    /// Whether the drawer is enabled.
    bool isEnable() const { return mEnable.ref(); }

    /// The context of the given view, or the first context when the view does not have one.
    const Context& getContext(s32 index) const {
        if (static_cast<u32>(index) < static_cast<u32>(mContexts.size()))
            return mContexts.getBufferPtr()[index];
        return mContexts.getBufferPtr()[0];
    }

    /// Advances the uniform block view of every context.
    void calc();
    void calcGPU(s32 index, const sead::Matrix34f& mtx, f32 a, f32 b, f32 c, f32 d) const;

    /// The texture allocated for the height or normal buffer.
    TextureData* createNormalBuffer_(DrawContext* draw_context, s32 index, u32 width, u32 height,
                                     bool clear, bool is_height) const;

    void release(s32 index) const;
    void clearNormalBuffer(DrawContext* draw_context, s32 index) const;
    void preDraw(DrawContext* draw_context, s32 index, const RenderTargetDepth& depth) const;
    /// Draws the height-to-normal pass into the context's normal buffer.
    void drawHeight2Normal(DrawContext* draw_context, const Context& context,
                           const TextureSampler& height_sampler,
                           const TextureSampler& input_sampler) const;
    void postDraw(DrawContext* draw_context, s32 index, const TextureData* texture) const;

private:
    /// Bits of mFlags.
    enum Flag {
        /// Enables the height buffer and the height-to-normal pass.
        Flag_HeightToNormal = 1 << 0,
    };

    mutable sead::Buffer<Context> mContexts;  // 0x1d8
    u32 mFlags;                               // 0x1e8
    u32 mViewIndex;                           // 0x1ec
    utl::DebugTexturePage mDebugTexturePage;  // 0x1f0
    utl::ParameterObj mParamObj;              // 0x430
    utl::Parameter<bool> mEnable;             // 0x460
    utl::Parameter<int> mResolutionMode;      // 0x480
};

KSYS_CHECK_SIZE_NX150(NormalDrawer, 0x4a0);

}  // namespace fx
}  // namespace agl
