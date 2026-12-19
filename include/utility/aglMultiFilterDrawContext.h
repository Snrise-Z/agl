#pragma once

#include <basis/seadTypes.h>
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureEnum.h"
#include "utility/aglDynamicTextureCache.h"

namespace agl {
class TextureData;
}  // namespace agl

namespace agl::utl {

// Render state that is threaded through the MultiFilter filter chain while a filter is being
// applied. Each filter reads the source texture from it, samples and renders through the embedded
// sampler and render target, and describes the requested output format and component selection.
class MultiFilterDrawContext {
public:
    agl::TextureData* mSrcTexture;     // 0x0
    agl::TextureData* mResultTexture;  // 0x8
    agl::TextureFormat mFormat;        // 0x10

private:
    u32 _14;  // 0x14

public:
    agl::TextureSampler mSampler;               // 0x18
    agl::RenderBuffer mRenderBuffer;            // 0x188
    agl::RenderTargetColor mRenderTargetColor;  // 0x1f0
    agl::TextureCompSel mAlphaCompSel;          // 0x368
    bool mCompSelChanged;  // 0x36c, requests the next filter to update the comp sel

    // The dynamic textures the filter chain allocates for this context.
    DynamicTextureCache mTextureCache;  // 0x370
};

KSYS_CHECK_SIZE_NX150(MultiFilterDrawContext, 0x3a0);

}  // namespace agl::utl
