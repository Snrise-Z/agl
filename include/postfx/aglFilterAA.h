#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadGraphicsContext.h>
#include <hostio/seadHostIONode.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglShaderStorageBlock.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

/// Anti-aliasing post effect.
class FilterAA : public utl::IParameterIO, public sead::hostio::Node {
public:
    class Context {
    public:
        Context();
        ~Context();

    private:
        void* _0;                                // 0x000
        RenderBuffer mRenderBuffer;              // 0x008
        RenderTargetColor mRenderTargetColor;    // 0x070
        RenderTargetDepth mRenderTargetDepth;    // 0x1e8
        TextureSampler mTextureSampler0;         // 0x360
        TextureSampler mTextureSampler1;         // 0x4d0
        TextureSampler mTextureSampler2;         // 0x640
        TextureData mTextureData0;               // 0x7b0
        GPUMemBlock<u8> mXXXMemBlock0;           // 0x8d8
        u8 _910[0x8];                            // 0x910
        TextureSampler mTextureSampler3;         // 0x918
        TextureData mTextureData1;               // 0xa88
        GPUMemBlock<u8> mXXXMemBlock1;           // 0xbb0
        u8 _be8[0xf8];                           // 0xbe8
        sead::GraphicsContext mGraphicsContext;  // 0xce0
        u8 _d58[0x10];                           // 0xd58
        TextureData mTextureData2;               // 0xd68
        GPUMemBlock<u8> mXXXMemBlock2;           // 0xe90
        UniformBlock mUniformBlock;              // 0xec8
        ShaderStorageBlock mShaderStorageBlock;  // 0xf40
    };

    KSYS_CHECK_SIZE_NX150(Context, 0xfc0);

    FilterAA();
    ~FilterAA();

private:
    /// The shader programs the filter passes are drawn with and the filter data of the passes that
    /// are not decompiled yet.
    u8 _1d8[0x6f0 - 0x1d8];  // 0x1d8

public:
    utl::ParameterObj mParameter;                    // 0x6f0
    utl::Parameter<s32> mAntialiasType;              // 0x720
    utl::Parameter<bool> mEnable;                    // 0x740
    utl::Parameter<s32> mFxaaDetectEdgeQuality;      // 0x760
    utl::Parameter<s32> mFxaaFetchTextureQuality;    // 0x780
    utl::Parameter<f32> mSubpixParam;                // 0x7a0
    utl::Parameter<f32> mMaxSpan;                    // 0x7c0
    utl::Parameter<f32> mSpanMultiply;               // 0x7e0
    utl::Parameter<f32> mSpanMinimum;                // 0x800
    utl::Parameter<bool> mFxaaReprojection;          // 0x820
    utl::Parameter<f32> mFxaaReprojectionMoveLimit;  // 0x840
    utl::Parameter<s32> mSmaaVariation;              // 0x860
    utl::Parameter<s32> mSmaaDetectEdgeQuality;      // 0x880
    utl::Parameter<s32> mSmaaLineDetectQuality;      // 0x8a0
    utl::Parameter<f32> mSmaaLineDetectThreshold;    // 0x8c0
    utl::Parameter<f32> mSmaaLineDetectLocalAdopt;   // 0x8e0
    utl::Parameter<s32> mSmaaWeightCalcQuality;      // 0x900
    utl::Parameter<f32> mSmaaVelocityPenaltyScale;   // 0x920
    utl::Parameter<u32> mDepthMaskFunc;              // 0x940
    utl::Parameter<f32> mDepthMaskReference;         // 0x960

private:
    u8 _980[0xa38 - 0x980];  // 0x980

public:
    sead::Buffer<Context> mContexts;  // 0xa38

private:
    /// The SMAA resource textures and their samplers.
    TextureData mSmaaSearchTextureData;          // 0xa48
    TextureData mSmaaAreaTextureData;            // 0xb70
    TextureSampler mSmaaSearchTextureSampler;    // 0xc98
    TextureSampler mSmaaAreaTextureSampler;      // 0xe08
    GPUMemBlock<u8> mSmaaSearchTextureMemBlock;  // 0xf78
    GPUMemBlock<u8> mSmaaAreaTextureMemBlock;    // 0xfb0

    /// The page the SMAA resource textures are registered with for the debug drawer.
    utl::DebugTexturePage mDebugTexturePage;  // 0xfe8
};
KSYS_CHECK_SIZE_NX150(FilterAA, 0x1228);
static_assert(offsetof(FilterAA, mParameter) == 0x6f0);
static_assert(offsetof(FilterAA, mAntialiasType) == 0x720);
static_assert(offsetof(FilterAA, mDepthMaskReference) == 0x960);
static_assert(offsetof(FilterAA, mContexts) == 0xa38);

}  // namespace pfx
}  // namespace agl
