#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "environment/aglEnvObj.h"
#include "postfx/aglDepthOfFieldParameter.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl::pfx {

/// The depth of field post effect.
class DepthOfField : public utl::ContextParameterBuffer<DepthOfField, DepthOfFieldParameter> {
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

    /// One vertex of a full-screen depth-of-field pass.
    // TODO: the vertex layout has not been decompiled yet.
    struct Vertex;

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
    void postRead_();

    sead::Buffer<Context> mContexts;                          // 0x5b8
    sead::Buffer<DepthOfFieldParameter*> mContextParameters;  // 0x5c8
    sead::Buffer<DepthOfFieldParameter> mParameterBuffer;     // 0x5d8
    utl::IParameterIO mParameterIO;                           // 0x5e8
    u8 _7b8[0x7c8 - 0x7b8];                                   // 0x7b8
    TextureSampler mTextureSampler;                           // 0x7c8
    u8 _938[0x950 - 0x938];                                   // 0x938
    utl::DebugTexturePage mDebugTexturePage;                  // 0x950
    GPUMemBlock<u32> mXXXMemBlock0;                           // 0xb90
    GPUMemBlock<u16> mXXXMemBlock1;                           // 0xbc8
    VertexBuffer mVertexBuffer0;                              // 0xc00
    VertexAttribute mVertexAttribute0;                        // 0xd20
    IndexStream mIndexStream0;                                // 0xf00
    GPUMemBlock<u32> mXXXMemBlock2;                           // 0xf60
    GPUMemBlock<u16> mXXXMemBlock3;                           // 0xf98
    VertexBuffer mVertexBuffer1;                              // 0xfd0
    VertexAttribute mVertexAttribute1;                        // 0x10f0
    IndexStream mIndexStream1;                                // 0x12d0
    bool mIsXXX;                                              // 0x1330
    utl::Parameter<bool> mXXX;                                // 0x1338
    TempVignetting mVignetting0;                              // 0x1358
    TempVignetting mVignetting1;                              // 0x1418
};

KSYS_CHECK_SIZE_NX150(DepthOfField, 0x14d8);

/// The environment object that owns a depth of field effect. Its definition is not needed yet.
class DepthOfFieldObj : public env::EnvObj {
public:
    SEAD_RTTI_OVERRIDE(DepthOfFieldObj, EnvObj)

    static const env::TypeInfo* sTypeInfo;
};

}  // namespace agl::pfx
