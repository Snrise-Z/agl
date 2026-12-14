#pragma once

#include <container/seadTList.h>
#include <hostio/seadHostIONode.h>
#include "utility/aglDynamicTextureCache.h"
#include "utility/aglMultiFilterUnit.h"
#include "utility/aglParameterIO.h"

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

namespace agl::utl {

class MultiFilterUnit;

// Only part of the class is modelled so far: the filter lists used by MultiFilterUnit, the result
// texture and the dynamic texture cache. The parameter lists and the result sampler that sit
// between them are not decompiled yet and stay unnamed.
class MultiFilter : public sead::hostio::Node, public IParameterIO {
public:
    void draw(agl::DrawContext*, const agl::TextureData&) const;
    void freeResultTexture() const;

    sead::TList<MultiFilterUnit*> mActiveFilterList;    // 0x1d8
    sead::TList<MultiFilterUnit*> mInactiveFilterList;  // 0x1f0

private:
    u8 _208[0x578 - 0x208];  // 0x208

public:
    mutable agl::TextureData* mResultTexture;  // 0x578

private:
    u8 _580[0x8e0 - 0x580];  // 0x580

public:
    mutable DynamicTextureCache mTextureCache;  // 0x8e0
};

}  // namespace agl::utl
