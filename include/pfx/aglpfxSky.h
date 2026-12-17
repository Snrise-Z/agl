#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"

namespace sead {
class Heap;
}

namespace agl {

class ShaderProgramArchive;

namespace pfx {

/// Sets up the shader programs used to render the sky.
class Sky {
public:
    /// One view's worth of sky render targets.
    class Context {
    public:
        ~Context();

    private:
        u8 _0;  // 0x000

        TextureSampler mTextureSampler0;        // 0x008
        TextureSampler mTextureSampler1;        // 0x178
        TextureSampler mTextureSampler2;        // 0x2e8
        u8 _458[0x10];                          // 0x458
        RenderBuffer mRenderBuffer;             // 0x468
        RenderTargetColor mRenderTargetColor0;  // 0x4d0
        RenderTargetColor mRenderTargetColor1;  // 0x648
        TextureSampler mTextureSampler3;        // 0x7c0
        TextureSampler mTextureSampler4;        // 0x930
        TextureSampler mTextureSampler5;        // 0xaa0
        TextureSampler mTextureSampler6;        // 0xc10
    };

    static void setUpShader(ShaderProgramArchive* archive, sead::Heap* heap);
};

}  // namespace pfx
}  // namespace agl
