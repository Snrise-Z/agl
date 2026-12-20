#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglUniformBlock.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "effect/aglFxCloudParam.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class TextureSampler;

namespace fx {

/// Procedural cloud rendering.
class Cloud : public sead::hostio::Node, public agl::utl::IParameterIO {
public:
    /// A single vertex of the cloud dome. The dome is drawn as a triangle list and only stores
    /// positions; the noise and shading are computed in the shader.
    struct Vertex {
        sead::Vector3f mPosition;  // 0x0
    };

    /// Per-view resources (uniform blocks, render target, ...) of the cloud.
    class Context {
    public:
        Context();
        ~Context();

    private:
        friend class Cloud;

        agl::UniformBlock mUniformBlock[27];        // 0x0
        agl::TextureSampler mTextureSampler;        // 0xca8
        mutable agl::TextureData* mpTextureData;    // 0xe18
        mutable agl::GPUMemAddrBase mMemAddr;       // 0xe20
        agl::TextureData mTextureData;              // 0xe38
        agl::RenderBuffer mRenderBuffer;            // 0xf60
        agl::RenderTargetColor mRenderTargetColor;  // 0xfc8
        sead::Vector3f mPosition;                   // 0x1140
        bool mIsReady;                              // 0x114c
    };

    Cloud();
    ~Cloud() override;

    void initialize(s32 contextNum, sead::Heap* heap);
    void freeSunOccRenderTexture() const;
    void updateViewGPU(s32 view_index, const sead::Matrix34f& view_mtx,
                       const sead::Matrix44f& proj_mtx, f32 near, f32 far, bool flag,
                       s32 block_index);
    void calc();

    void draw(agl::DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              s32 block_index) const;
    /// Invalidates the GPU cache of the render target the cloud was drawn into.
    void finishRenderTexture(agl::DrawContext* draw_context, s32 view_index) const;

    /// Registers a cloud texture that the shader samples. A texture named "cloudTexture" is the
    /// default one and is skipped.
    void addCloudTexture(const sead::SafeString& name, const TextureSampler* sampler);
    void clearCloudTexture();

    /// Whether the cloud is rendered at all.
    bool isEnable() const { return mIsEnable.ref(); }

    /// Whether the cloud is drawn into the reduced quarter resolution buffer.
    bool isDrawReduceBuffer() const { return mIsDrawReduceBuffer.ref(); }

    /// Whether the cloud allocates the reduced quarter resolution buffer itself.
    bool isForceReduceBuffer() const { return mIsForceReduceBuffer; }

    /// Sets the scale applied to the cloud dome's texture coordinates.
    void setCloudTexScale(f32 scale) { mCloudTexScale = scale; }

    /// The parameters of the cloud layer at the given index, one per cloud layer. The sky manager
    /// syncs the sky parameters into them.
    CloudParam& getCloudParam(s32 index) const { return mCloudParam[index]; }

private:
    void initVertex_(s32 numAround, s32 numHeight, sead::Heap* heap);
    void initIndex_(s32 numAround, s32 numHeight, sead::Heap* heap);
    void initVertexSunOcc_(u32 size, sead::Heap* heap);
    void initIndexSunOcc_(u32 size, sead::Heap* heap);
    void allocSunOccRenderTexture(sead::Heap* heap);

    void drawCloudImpl(agl::DrawContext* draw_context, s32 view_index,
                       const RenderBuffer& render_buffer, bool sun_occ, s32 block_index) const;
    void drawSunOcc(agl::DrawContext* draw_context, s32 view_index,
                    const RenderBuffer& render_buffer) const;
    /// The context of the given view, or the first context when the view does not have one.
    Context& getContext_(s32 view_index) const {
        Context* context = &mpContexts[view_index];
        if (static_cast<u32>(view_index) >= static_cast<u32>(mContextNum))
            context = mpContexts;
        return *context;
    }

    /// Writes a scalar element of a cloud parameter uniform block.
    static void setParam_(UniformBlock& block, s32 elem_index, f32 value) {
        block.setData_(block.mGpuAddr, elem_index, &value, 0, 1);
    }

    static void setParam_(UniformBlock& block, s32 elem_index, s32 value) {
        block.setData_(block.mGpuAddr, elem_index, &value, 0, 1);
    }

    /// Writes a vector element of a cloud parameter uniform block.
    template <typename T>
    static void setParam_(UniformBlock& block, s32 elem_index, const T& value) {
        block.setData_(block.mGpuAddr, elem_index, &value, 0, 1);
    }

    /// Flushes the CPU cache of the view of a uniform block that was just written.
    static void flushUniformBlock_(const UniformBlock& block) {
        GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
        addr.flushCPUCache(block.mSize);
    }

    /// A registered cloud texture: its name and the sampler that was bound to it.
    struct Texture {
        sead::SafeString mName;                // 0x0
        const agl::TextureSampler* mpSampler;  // 0x10
    };

    static constexpr u32 cCloudTextureNum = 16;

    /// The cloud texture registered at the given slot; a slot at the end of the registered
    /// textures wraps around to the first one.
    const Texture& getCloudTexture_(s32 index) const {
        u32 tex_index = 0;
        if (static_cast<u32>(index) < static_cast<u32>(mCloudTextureNum - 1))
            tex_index = static_cast<u32>(index);
        return mCloudTexture[tex_index];
    }

    /// Copies the texture of the registered cloud texture into texture_data and binds it to the
    /// sampler.
    void bindCloudTexture_(s32 tex_no, TextureData& texture_data, TextureSampler& sampler) const {
        const TextureSampler* registered = getCloudTexture_(tex_no).mpSampler;
        texture_data = registered->getTextureData();
        sampler.applyTextureData(registered->getTextureData());
    }

    agl::utl::DebugTexturePage mDebugTexturePage;  // 0x1d8
    agl::utl::ParameterObj mParameterObj;          // 0x418

    agl::utl::Parameter<bool> mIsEnable;            // 0x448
    agl::utl::Parameter<bool> mIsDrawReduceBuffer;  // 0x468
    agl::utl::Parameter<bool> mIsDisableFarClip;    // 0x488
    agl::utl::Parameter<bool> mIsDisableDepthTest;  // 0x4a8
    agl::utl::Parameter<bool> mIsSyncSunPosition;   // 0x4c8
    agl::utl::Parameter<s32> mDrawOrder;            // 0x4e8
    agl::utl::Parameter<f32> mCloudColorScale;      // 0x508
    agl::utl::Parameter<sead::Color4f> mFogColor;   // 0x528
    agl::utl::Parameter<f32> mFogNear;              // 0x550
    agl::utl::Parameter<f32> mFogFar;               // 0x570
    agl::utl::Parameter<f32> mAttenuationForSky;    // 0x590
    agl::utl::Parameter<s32> mSunOccBufSize;        // 0x5b0

    sead::Matrix44f mViewMatrix;  // 0x5d0

    const agl::TextureSampler* mpTextureSampler = nullptr;  // 0x610
    bool mIsForceReduceBuffer;                              // 0x618
    sead::Vector2f mReduceBufferScale;                      // 0x61c
    f32 mSunOccTexScale;                                    // 0x624
    s32 mContextNum = 0;                                    // 0x628
    Context* mpContexts = nullptr;                          // 0x630
    mutable Context mContext[2];                            // 0x638
    s32 mCalcToggle;                                        // 0x28d8
    mutable CloudParam mCloudParam[3];                      // 0x28e0

    agl::VertexAttribute mVertexAttribute;           // 0x6df8
    agl::IndexStream mIndexStream;                   // 0x6fd8
    agl::GPUMemBlock<Vertex> mVertexMemBlock;        // 0x7038
    agl::GPUMemBlock<u16> mIndexMemBlock;            // 0x7070
    agl::VertexBuffer mVertexBuffer;                 // 0x70a8
    agl::VertexAttribute mSunOccVertexAttribute;     // 0x71c8
    agl::IndexStream mSunOccIndexStream;             // 0x73a8
    agl::GPUMemBlock<Vertex> mSunOccVertexMemBlock;  // 0x7408
    agl::GPUMemBlock<u16> mSunOccIndexMemBlock;      // 0x7440
    agl::VertexBuffer mSunOccVertexBuffer;           // 0x7478

    f32 mCloudDrawParam;                      // 0x7598
    bool mIsCloudTextureValid;                // 0x759c
    Texture mCloudTexture[cCloudTextureNum];  // 0x75a0
    u32 mCloudTextureNum;                     // 0x7720
    f32 mCloudTexScale = 1.0f;                // 0x7724
    mutable bool mIsSunOccAllocated = false;  // 0x7728 (guards freeSunOccRenderTexture())
    mutable s32 mSunOccIndex = 0;             // 0x772c
    mutable f32 mSunOccScale = 1.0f;          // 0x7730
    bool mIsSunOccEnable = false;             // 0x7734
    bool mIsSubTexEnable = false;             // 0x7735
    void* mpSubTex = nullptr;                 // 0x7738
    /// Factor applied to the sky scale of a cloud layer: the first value defines how far the dome
    /// reaches for the far clip test, the second one scales the dome itself.
    sead::Vector2f mSkyScaleFactor;         // 0x7740
    sead::Vector2f mCloudScrollValue = {};  // 0x7748
    s32 mNoiseTime = 0;                     // 0x7750
};

KSYS_CHECK_SIZE_NX150(Cloud, 0x7758);

}  // namespace fx
}  // namespace agl
