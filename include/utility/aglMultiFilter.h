#pragma once

#include <container/seadTList.h>
#include <hostio/seadHostIONode.h>
#include "common/aglTextureEnum.h"
#include "utility/aglDynamicTextureCache.h"
#include "utility/aglMultiFilterResultInfo.h"
#include "utility/aglMultiFilterUnit.h"
#include "utility/aglParameterIO.h"
#include "utility/aglTrimming.h"

namespace sead {
class LogicalFrameBuffer;
class Viewport;
}  // namespace sead

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

namespace agl::utl {

class MultiFilterUnit;

// Only part of the class is modelled so far: the filter lists used by MultiFilterUnit, the result
// texture, the result info, the result sampler, the alpha component selection and the dynamic
// texture cache. The filter units themselves and the parameter lists that sit between them are
// not decompiled yet and stay unnamed.
class MultiFilter : public sead::hostio::Node, public IParameterIO {
public:
    void draw(agl::DrawContext*, const agl::TextureData&) const;
    void freeResultTexture() const;

    // Fills mResultInfo from the source size and the active filter units and returns it.
    const MultiFilterResultInfo& calcResultInfo(s32 width, s32 height) const;

    void drawDebug(agl::DrawContext*, const sead::LogicalFrameBuffer&, const sead::Viewport&) const;

    // Selects whether the result texture's alpha channel is sampled or replaced with an opaque
    // value.
    void setUseTextureAlpha(bool use_texture_alpha);

    sead::TList<MultiFilterUnit*> mActiveFilterList;    // 0x1d8
    sead::TList<MultiFilterUnit*> mInactiveFilterList;  // 0x1f0

private:
    u8 _208[0x578 - 0x208];  // 0x208

public:
    mutable agl::TextureData* mResultTexture;  // 0x578

private:
    u8 _580[0x8d8 - 0x580];  // 0x580

public:
    TextureCompSel mAlphaCompSel;  // 0x8d8

private:
    u8 _8dc[0x8e0 - 0x8dc];  // 0x8dc

public:
    mutable DynamicTextureCache mTextureCache;  // 0x8e0
    mutable MultiFilterResultInfo mResultInfo;  // 0x910

private:
    u32 _924 = 0;  // 0x924

public:
    bool mIsEnabled = true;     // 0x928
    bool mIsDebugDraw = false;  // 0x929

private:
    u8 _92a[6];              // 0x92a
    u64 _930 = 0;            // 0x930
    u8 _938[0x988 - 0x938];  // 0x938

public:
    Trimming mResultSampler;  // 0x988
};

KSYS_CHECK_SIZE_NX150(MultiFilter, 0xae0);

}  // namespace agl::utl
