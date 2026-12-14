#pragma once

#include <basis/seadTypes.h>
#include <thread/seadAtomic.h>
#include "common/aglTextureEnum.h"
#include "detail/aglCompSel.h"

namespace agl {
class TextureData;
}  // namespace agl

namespace agl::utl {

// Render state that is threaded through the MultiFilter filter chain while a filter is being
// applied. Each filter reads the source texture from it, allocates/updates the result texture and
// describes the requested output format and component selection.
// Only the fields the filter unit methods touch so far are modelled; the sampler, render target
// and viewport state between 0x14 and 0x174 and between 0x17d and 0x368 has not been decompiled
// yet.
class MultiFilterDrawContext {
public:
    agl::TextureData* mSrcTexture;     // 0x0
    agl::TextureData* mResultTexture;  // 0x8
    agl::TextureFormat mFormat;        // 0x10

private:
    u8 _14[0x174 - 0x14];  // 0x14

public:
    agl::detail::CompSel mCompSel;  // 0x174
    sead::Atomic<u32> mFlags;       // 0x178
    u8 mFlag;                       // 0x17c, bit 1 is set when the output format is applied

private:
    u8 _17d[0x368 - 0x17d];  // 0x17d

public:
    agl::TextureCompSel mAlphaCompSel;  // 0x368
    bool mCompSelChanged;               // 0x36c, requests the next filter to update the comp sel
};

}  // namespace agl::utl
