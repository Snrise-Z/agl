#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadFrameBuffer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::fx {

/// The radial blur post effect.
class RadialBlur : public sead::hostio::Node {
public:
    /// One vertex of a blur pass: its position on the blur disc, which has a radius of 0.5.
    struct Vertex {
        /* 0x0 */ sead::Vector2f mPosition;
    };
    KSYS_CHECK_SIZE_NX150(Vertex, 0x8);

    /// The parameters of one blur.
    struct BlurParameter {
        BlurParameter();

        /* 0x00 */ sead::Vector3f mPosition;
        /* 0x0c */ f32 mBias;
        /* 0x10 */ f32 mAttenuation;
        /// The transform the blur center is projected with; four four-component rows.
        /* 0x14 */ sead::Vector4f mValues[4];
        /* 0x54 */ bool mIsEnable;
        /// Offset of the blur center along the view direction.
        /* 0x58 */ f32 mDepthOffset;
        /* 0x5c */ bool mIsUseColor;
        /* 0x60 */ u32 mDivideNum;
        /* 0x64 */ u32 mSampleNum;
        /* 0x68 */ u32 mMode;
        /* 0x6c */ f32 mScale;
        /* 0x70 */ s32 mIteration;
    };
    KSYS_CHECK_SIZE_NX150(BlurParameter, 0x74);

    /// The data the radial blur shares with the code that places the effects: the blur parameters
    /// themselves and the GPU resources the blur passes are drawn with.
    struct SharedData {
        /* 0x00 */ sead::Buffer<u32> mVisibility;
        /* 0x10 */ sead::Buffer<BlurParameter> mElements;
        /* 0x20 */ u32 mFlags = 0;
        /* 0x24 */ BlurParameter mInlineElement;
        /* 0x98 */ s32 mUsedNum;
        /* 0xa0 */ utl::DebugTexturePage mDebugTexturePage;
        /* 0x2e0 */ VertexAttribute mVertexAttribute;
        /* 0x4c0 */ IndexStream mIndexStream;
    };
    KSYS_CHECK_SIZE_NX150(SharedData, 0x520);

    /// The render targets and textures of one blur context.
    class Context {
    public:
        /// One blur center together with the screen-space bias of its blur.
        struct ScreenParameter {
            /* 0x00 */ sead::Vector3f mPosition;
            /* 0x0c */ f32 mBias;
        };
        KSYS_CHECK_SIZE_NX150(ScreenParameter, 0x10);

        Context() { mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor); }
        ~Context();

        void calc(const SharedData& shared_data, const sead::Matrix34f& view,
                  const sead::Matrix44f& projection);

        void draw(agl::DrawContext* draw_context, int view_index, const SharedData& shared_data,
                  const agl::RenderBuffer& render_buffer,
                  const agl::TextureData& texture_data) const;

        void draw2D(agl::DrawContext* draw_context, int view_index, const SharedData& shared_data,
                    const agl::RenderBuffer& render_buffer,
                    const agl::TextureData& texture_data) const;

        void allocHalfBufferTexture(agl::DrawContext* draw_context,
                                    const agl::TextureData& texture_data) const;

        void updateHalfBuffer(agl::DrawContext* draw_context, int view_index,
                              const SharedData& shared_data, const agl::RenderBuffer& render_buffer,
                              const agl::TextureData& texture_data) const;

        void drawToReduceTexture_(agl::DrawContext* draw_context, int view_index,
                                  const BlurParameter& blur, const SharedData& shared_data,
                                  const ScreenParameter& screen,
                                  const agl::TextureData& texture_data) const;

        void drawToRenderBuffer_(agl::DrawContext* draw_context, int view_index,
                                 const BlurParameter& blur, const SharedData& shared_data,
                                 const ScreenParameter& screen) const;

    private:
        friend class RadialBlur;

        /* 0x000 */ sead::Buffer<ScreenParameter> mScreenParams;
        /* 0x010 */ ScreenParameter mCenter;
        /* 0x020 */ sead::Buffer<s32> mIndices;
        /* 0x030 */ mutable agl::TextureData* mReduceTexture = nullptr;
        /* 0x038 */ mutable agl::GPUMemVoidAddr mReduceAddr{};
        /* 0x050 */ mutable agl::TextureData mTextureData;
        /* 0x178 */ mutable agl::RenderBuffer mRenderBuffer;
        /* 0x1e0 */ mutable agl::RenderTargetColor mRenderTargetColor;
        /* 0x358 */ mutable agl::TextureSampler mTextureSampler;
        /* 0x4c8 */ mutable agl::TextureData* mHalfBufferTexture = nullptr;
        /* 0x4d0 */ mutable agl::GPUMemVoidAddr mHalfBufferAddr{};
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x4e8);

    RadialBlur();
    virtual ~RadialBlur();

    /// Allocates the buffers of every view and the blur mesh the blur passes are drawn with.
    void initialize(int view_num, int element_num, sead::Heap* heap);

    void calc();
    void calcView(int view_index, const sead::Matrix34f& view, const sead::Matrix44f& projection);

    void updateGPU();
    void updateViewGPU(int view_index);

    void draw(agl::DrawContext* draw_context, int view_index,
              const agl::RenderBuffer& render_buffer, const agl::TextureData& texture_data) const;
    void draw2D(agl::DrawContext* draw_context, int view_index,
                const agl::RenderBuffer& render_buffer, const agl::TextureData& texture_data,
                const agl::TextureData&) const;

    void allocReduceTexture(agl::DrawContext* draw_context, int view_index,
                            const agl::TextureData& texture_data) const;
    void freeReduceTexture(int view_index) const;

    /* 0x08 */ SharedData mSharedData;
    /* 0x528 */ sead::Buffer<Context> mContext;
    /// The mesh the blur passes are drawn with: the vertices and indices of the blur disc and the
    /// vertex buffer that describes the vertices.
    /* 0x538 */ GPUMemBlock<Vertex> mVertex;
    /* 0x570 */ GPUMemBlock<u16> mIndex;
    /* 0x5a8 */ VertexBuffer mVertexBuffer;

private:
    void initVertex_(int num_around, int num_ring, sead::Heap* heap);
    void initIndex_(int num_around, int num_ring, sead::Heap* heap);
};
KSYS_CHECK_SIZE_NX150(RadialBlur, 0x6c8);

}  // namespace agl::fx
