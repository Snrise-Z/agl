#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureEnum.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace pfx {

/// The auto exposure post effect.
class AutoExposure {
public:
    /// A render target the auto exposure passes write to, together with the sampler that reads it
    /// back.
    class ResultBuffer {
    public:
        void Create(sead::Heap* heap, s32 width, s32 height, TextureFormat format);
        void Bind(DrawContext* draw_context);

    private:
        s32 mWidth;                            // 0x000
        s32 mHeight;                           // 0x004
        TextureSampler mTextureSampler;        // 0x008
        RenderTargetColor mRenderTargetColor;  // 0x178
        RenderBuffer mRenderBuffer;            // 0x2f0
        TextureData mTextureData;              // 0x358
        GPUMemAddrBase mImageAddr;             // 0x480
    };

    /// One view's worth of auto exposure result buffers.
    class Context {
    public:
        Context();
        ~Context();

    private:
        TextureSampler mTextureSampler0;  // 0x000
        TextureSampler mTextureSampler1;  // 0x170
        ResultBuffer mResultBuffer0;      // 0x2e0
        ResultBuffer mResultBuffer1;      // 0x778
        ResultBuffer mResultBuffer2;      // 0xc10
        ResultBuffer mResultBuffer3;      // 0x10a8
        // Written by AutoExposure::initialize(), not read by the decompiled code yet.
        u32 _1540;  // 0x1540
        u32 _1544;  // 0x1544
        u8 _1548;   // 0x1548
    };

    KSYS_CHECK_SIZE_NX150(Context, 0x1550);
};

}  // namespace pfx
}  // namespace agl
