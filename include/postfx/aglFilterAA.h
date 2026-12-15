#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadGraphicsContext.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglShaderStorageBlock.h"
#include "detail/aglUniformBlock.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

/// Anti-aliasing post effect.
class FilterAA {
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
        u8 _fb8[0x8];                            // 0xfb8
    };

    KSYS_CHECK_SIZE_NX150(Context, 0xfc0);

    FilterAA();
    ~FilterAA();
};

}  // namespace pfx
}  // namespace agl
