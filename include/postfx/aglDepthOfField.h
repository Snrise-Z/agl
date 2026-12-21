#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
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
#include "common/aglTextureEnum.h"
#include "environment/aglEnvObj.h"
#include "postfx/aglDepthOfFieldParameter.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

/// The depth of field post effect.
class DepthOfField : public utl::ContextParameterBuffer<DepthOfField, DepthOfFieldParameter>,
                     public utl::IParameterIO,
                     public sead::hostio::Node {
public:
    /// One view's worth of depth of field textures and render targets.
    class Context {
    public:
        /// Sets the sampler state the passes read the context's textures with: linear filtering,
        /// picking the mip level of the mipmap textures nearest. Inlined into the shared context
        /// buffer setup because it is called once per context there.
        KSYS_ALWAYS_INLINE void initialize(sead::Heap*) {
            mTextureSampler0.mSamplerObject.mMagFilter = 1;
            mTextureSampler0.mSamplerObject.mMinFilter = 1;
            mTextureSampler0.mSamplerObject.mMipFilter = 0;
            mTextureSampler0.setDirtyFlag(4);

            mTextureSampler1.mSamplerObject.mMagFilter = 1;
            mTextureSampler1.mSamplerObject.mMinFilter = 1;
            mTextureSampler1.mSamplerObject.mMipFilter = 0;
            mTextureSampler1.setDirtyFlag(4);

            mBlurMipMapSampler.mSamplerObject.mMagFilter = 1;
            mBlurMipMapSampler.mSamplerObject.mMinFilter = 1;
            mBlurMipMapSampler.mSamplerObject.mMipFilter = 1;
            mBlurMipMapSampler.setDirtyFlag(4);

            mDepthMipMapSampler.mSamplerObject.mMagFilter = 1;
            mDepthMipMapSampler.mSamplerObject.mMinFilter = 1;
            mDepthMipMapSampler.mSamplerObject.mMipFilter = 1;
            mDepthMipMapSampler.setDirtyFlag(4);

            mTextureSampler2.mSamplerObject.mMagFilter = 1;
            mTextureSampler2.mSamplerObject.mMinFilter = 1;
            mTextureSampler2.mSamplerObject.mMipFilter = 1;
            mTextureSampler2.setDirtyFlag(4);

            mBlurMipMapTextureData = nullptr;
            mDepthMipMapTextureData = nullptr;
        }

        TextureSampler mTextureSampler0;       // 0x000
        TextureSampler mTextureSampler1;       // 0x170
        RenderBuffer mRenderBuffer;            // 0x2e0
        RenderTargetColor mRenderTargetColor;  // 0x348
        /// The blur mipmap texture allocBuffer stores in the context; the draw frees it.
        const TextureData* mBlurMipMapTextureData;  // 0x4c0
        TextureSampler mBlurMipMapSampler;          // 0x4c8
        /// The depth mipmap texture allocBuffer stores in the context; the draw frees it.
        const TextureData* mDepthMipMapTextureData;  // 0x638
        TextureSampler mDepthMipMapSampler;          // 0x640
        TextureSampler mTextureSampler2;             // 0x7b0
    };

    KSYS_CHECK_SIZE_NX150(Context, 0x920);

    /// One vertex of the full-screen geometry the depth of field passes draw. The second
    /// attribute holds the sample weight and the reduction level of the vertex.
    struct Vertex {
        sead::Vector2f mPos;    // 0x0
        sead::Vector2f mParam;  // 0x8
    };

    KSYS_CHECK_SIZE_NX150(Vertex, 0x10);

    /// The GPU buffers and the draw state of one of the two depth of field geometries.
    struct Group {
        GPUMemBlock<Vertex> mVertexMemBlock;  // 0x000
        GPUMemBlock<u16> mIndexMemBlock;      // 0x038
        VertexBuffer mVertexBuffer;           // 0x070
        VertexAttribute mVertexAttribute;     // 0x190
        IndexStream mIndexStream;             // 0x370
    };

    KSYS_CHECK_SIZE_NX150(Group, 0x3d0);

    /// One depth of field pass of one view: the context and parameters it reads and the render
    /// buffer and depth range it draws with.
    struct DrawArg {
        s32 mViewIndex;                       // 0x00
        s32 mPass;                            // 0x04
        Context* mContext;                    // 0x08
        const DepthOfFieldParameter* mParam;  // 0x10
        const RenderBuffer* mRenderBuffer;    // 0x18
        f32 mDepthNear;                       // 0x20
        f32 mDepthFar;                        // 0x24
        s32 mWidth;                           // 0x28
        s32 mHeight;                          // 0x2c
        bool mIsIndirect;                     // 0x30
        u8 _31[0x38 - 0x31];                  // 0x31
    };

    KSYS_CHECK_SIZE_NX150(DrawArg, 0x38);

    /// A per-shape sub-object that holds the shape parameters of one vignetting layer.
    class TempVignetting : public utl::IParameterObj {
    public:
        TempVignetting(DepthOfField* owner, s32 index, const sead::SafeString& name);

        bool preWrite_() const override;
        void postRead_() override;

        utl::Parameter<s32> mType;              // 0x30
        utl::Parameter<sead::Vector2f> mRange;  // 0x50
        utl::Parameter<sead::Vector2f> mScale;  // 0x70
        utl::Parameter<sead::Vector2f> mTrans;  // 0x90
        DepthOfField* mOwner;                   // 0xb0
        s32 mIndex;                             // 0xb8
    };

    KSYS_CHECK_SIZE_NX150(TempVignetting, 0xc0);

    DepthOfField();
    ~DepthOfField();

    void initialize(s32 index, sead::Heap* heap);
    void postRead_() override;
    void postCopyParameter(s32 index, const utl::IParameterObj* obj1,
                           const utl::IParameterObj* obj2, f32 t) override;

    /// Allocates the blur and depth mipmap textures of one view from the texture allocator.
    void allocBuffer(DrawContext* draw_context, s32 view_index, TextureFormat format, s32 width,
                     s32 height) const;

    /// Draws the depth of field of one view, using the render buffer's depth target as the source
    /// texture.
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              f32 depth_near, f32 depth_far) const;

    /// Draws the depth of field of one view with an explicit texture the effect reads.
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              const TextureData& texture_data, bool is_indirect, f32 depth_near,
              f32 depth_far) const;

    /// The indirect texture the effect was last given, sampled by the compose pass.
    const TextureData* mIndirectTextureData = nullptr;  // 0x7c0
    TextureSampler mTextureSampler;                     // 0x7c8
    /// Selects the compose path: 2 draws the blur texture directly instead of composing it.
    s32 mDrawMode = 0;  // 0x938
    /// The texture coordinate scale of the mipmap passes.
    f32 mMipMapUvScale = 1.0f;  // 0x93c
    /// The scale and rotation of the indirect texture the compose pass applies.
    f32 mComposeScale = 1.0f;                 // 0x940
    f32 mComposeRotation = 0.0f;              // 0x944
    f32 mComposeBlend = 0.75f;                // 0x948
    u8 _94c[0x950 - 0x94c];                   // 0x94c
    utl::DebugTexturePage mDebugTexturePage;  // 0x950
    /// The geometry of the blur mipmap and depth mipmap passes.
    Group mGroups[2];  // 0xb90
    /// Set by the constructor; no decompiled code reads it yet.
    bool mIsInitialized = true;    // 0x1330
    utl::Parameter<bool> mEnable;  // 0x1338
    TempVignetting mVignetting0;   // 0x1358
    TempVignetting mVignetting1;   // 0x1418

private:
    void initVertex_(sead::Heap* heap);
    void initIndex_(sead::Heap* heap);
    void drawColorMipMap_(DrawContext* draw_context, const DrawArg& arg) const;
    void drawDepthMipMap_(DrawContext* draw_context, const DrawArg& arg) const;
    void drawCompose_(DrawContext* draw_context, const DrawArg& arg) const;
    void drawVignetting_(DrawContext* draw_context, const DrawArg& arg) const;
};

KSYS_CHECK_SIZE_NX150(DepthOfField, 0x14d8);

/// The environment object that owns a depth of field effect. Its definition is not needed yet.
class DepthOfFieldObj : public env::EnvObj {
public:
    SEAD_RTTI_OVERRIDE(DepthOfFieldObj, EnvObj)

    static const env::TypeInfo* sTypeInfo;
};

}  // namespace pfx
}  // namespace agl
