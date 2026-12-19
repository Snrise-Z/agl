#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "environment/aglEnvObj.h"
#include "postfx/aglBloomParameter.h"
#include "utility/aglContextParameterBuffer.h"
#include "utility/aglDevTools.h"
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
        TextureData* mTextureData[5] = {};  // 0x000
    };

    /// One view's worth of bloom render targets.
    class Context {
    public:
        ~Context();

        /// Resets the per-view bloom state. Inlined into the shared context buffer setup because it
        /// is called once per context there.
        KSYS_ALWAYS_INLINE void initialize(sead::Heap* heap) {
            // The original marks the component selection dirty twice, so the sampler is reset with
            // the same component selection and dirtied again here.
            mTextureSampler2.setCompSel(
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_G,
                TextureCompSel::cTextureCompSel_B, TextureCompSel::cTextureCompSel_One);
            mTextureSampler2.setCompSel(
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_G,
                TextureCompSel::cTextureCompSel_B, TextureCompSel::cTextureCompSel_One);
            mDepthNear = utl::DevTools::calcScale(0.1f);
            mDepthFar = utl::DevTools::calcScale(10000.0f);
            mScaleY = 1.0f;
            mScale = 0.25f;
            mAspect = 1.0f;
            mScaleX = 1.0f;
            mDynamicTextureCache.initialize(0x80, heap);
            mSrcTextureSampler = nullptr;
        }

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
        const TextureSampler* mSrcTextureSampler;       // 0xc48, sampled back by Bloom::draw_
        f32 mScale;                                     // 0xc50
        f32 mAspect;                                    // 0xc54
        f32 mScaleX;                                    // 0xc58
        f32 mScaleY;                                    // 0xc5c
        f32 mDepthNear;                                 // 0xc60
        f32 mDepthFar;                                  // 0xc64
        utl::DynamicTextureCache mDynamicTextureCache;  // 0xc68
    };

    KSYS_CHECK_SIZE_NX150(Context, 0xc98);

    sead::Buffer<Context> mContexts;                   // 0x580
    sead::Buffer<BloomParameter*> mContextParameters;  // 0x590
    sead::Buffer<BloomParameter> mParameterBuffer;     // 0x5a0
};

/// The environment object that owns a bloom effect. Its definition is not needed yet.
class BloomObj : public env::EnvObj {
public:
    SEAD_RTTI_OVERRIDE(BloomObj, EnvObj)

    static const env::TypeInfo* sTypeInfo;
};

}  // namespace pfx
}  // namespace agl
