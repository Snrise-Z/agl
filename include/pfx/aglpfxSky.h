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

    /// The view independent parameters of the static sky model: the heights and the mie
    /// scattering terms the Rayleigh and mie phases of the sky are computed with.
    struct RenderingParameterStatic {
        /* 0x00 */ f32 mRayleighBaseHeight;
        /* 0x04 */ f32 mMieBaseHeight;
        /* 0x08 */ f32 mMieScatteringCoeff;
        /* 0x0c */ f32 mMieSymmetricalProp;
    };

    /// Applies the given parameters to the static sky model; mark_dirty makes the sky mark its
    /// rendering parameters as changed.
    void setRenderingParameterStatic(const RenderingParameterStatic& param, bool mark_dirty);

    static void setUpShader(ShaderProgramArchive* archive, sead::Heap* heap);
};

}  // namespace pfx
}  // namespace agl
