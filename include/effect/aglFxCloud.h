#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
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

private:
    void initVertex_(s32 numAround, s32 numHeight, sead::Heap* heap);
    void initIndex_(s32 numAround, s32 numHeight, sead::Heap* heap);
    void initVertexSunOcc_(u32 size, sead::Heap* heap);
    void initIndexSunOcc_(u32 size, sead::Heap* heap);
    void allocSunOccRenderTexture(sead::Heap* heap);

    /// A registered cloud texture: its name and the sampler that was bound to it.
    struct Texture {
        sead::SafeString mName;                // 0x0
        const agl::TextureSampler* mpSampler;  // 0x10
    };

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
    Context mContext[2];                                    // 0x638
    s32 mCalcToggle;                                        // 0x28d8
    CloudParam mCloudParam[3];                              // 0x28e0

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

    s32 mCloudDrawParam;                      // 0x7598
    bool mIsCloudTextureValid;                // 0x759c
    Texture mCloudTexture[16];                // 0x75a0
    s32 mCloudTextureNum;                     // 0x7720
    f32 mCloudTexScale = 1.0f;                // 0x7724
    mutable bool mIsSunOccAllocated = false;  // 0x7728 (guards freeSunOccRenderTexture())
    s32 mSunOccIndex = 0;                     // 0x772c
    f32 mSunOccScale = 1.0f;                  // 0x7730
    bool mIsSunOccEnable = false;             // 0x7734
    bool mIsSubTexEnable = false;             // 0x7735
    void* mpSubTex = nullptr;                 // 0x7738
    sead::Vector2f mCloudScrollSpeed;         // 0x7740
    sead::Vector2f mCloudScrollValue = {};    // 0x7748
    s32 mNoiseTime = 0;                       // 0x7750
};

KSYS_CHECK_SIZE_NX150(Cloud, 0x7758);

}  // namespace fx
}  // namespace agl
