#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "environment/aglEnvObj.h"
#include "postfx/aglBloomParameter.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglDynamicTextureCache.h"

namespace agl {

class DrawContext;

namespace pfx {

/// The bloom post effect.
class Bloom : public utl::ContextParameterBuffer<Bloom, BloomParameter> {
public:
    /// The five render targets the bloom detection and blur passes write to.
    class MRT {
    public:
        void free(utl::DynamicTextureCache* cache);
        void entry(DrawContext* draw_context, s32 index, const utl::DebugTexturePage& page) const;

    private:
        TextureData* mTextureData[5];  // 0x000
    };

    /// One view's worth of bloom render targets.
    class Context {
    public:
        ~Context();

    private:
        TextureSampler mTextureSampler0;                // 0x000
        TextureSampler mTextureSampler1;                // 0x170
        TextureSampler mTextureSampler2;                // 0x2e0
        TextureSampler mTextureSampler3;                // 0x450
        RenderBuffer mRenderBuffer;                     // 0x5c0
        MRT mMRT0;                                      // 0x628
        TextureSampler mTextureSampler4;                // 0x650
        RenderTargetColor mRenderTargetColor0;          // 0x7c0
        MRT mMRT1;                                      // 0x938
        TextureSampler mTextureSampler5;                // 0x960
        RenderTargetColor mRenderTargetColor1;          // 0xad0
        u8 _c48[0x20];                                  // 0xc48, read by Bloom::draw_ only
        utl::DynamicTextureCache mDynamicTextureCache;  // 0xc68
    };

    KSYS_CHECK_SIZE_NX150(Context, 0xc98);
};

/// The environment object that owns a bloom effect. Its definition is not needed yet.
class BloomObj : public env::EnvObj {
public:
    static const env::TypeInfo* sTypeInfo;
};

}  // namespace pfx
}  // namespace agl
