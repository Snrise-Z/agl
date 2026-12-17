#pragma once

#include <container/seadTList.h>
#include <hostio/seadHostIONode.h>
#include "KingSystem/Utils/Types.h"
#include "common/aglTextureEnum.h"
#include "utility/aglDynamicTextureCache.h"
#include "utility/aglMultiFilterDrawContext.h"
#include "utility/aglMultiFilterResultInfo.h"
#include "utility/aglMultiFilterUnit.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"
#include "utility/aglTrimming.h"

namespace sead {
class Heap;
class LogicalFrameBuffer;
class Viewport;
}  // namespace sead

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

namespace agl::utl {

class DebugTexturePage;

// A chain of image filters applied to a source texture. The filters are created per filter type
// and each of the four variants of a type can be active at the same time; active filters move
// from the per-type inactive list to mActiveFilterList. The whole chain is stored in the
// parameter IO, so the active filters and their order are part of the saved parameter archive.
class MultiFilter : public sead::hostio::Node, public IParameterIO {
public:
    static constexpr s32 cFilterTypeNum = 7;
    static constexpr s32 cFilterUnitNumPerType = 4;

    MultiFilter();
    ~MultiFilter() override;

    void initialize(sead::Heap* heap, sead::Heap* heap2);

    void draw(agl::DrawContext* draw_context, const agl::TextureData& texture) const;

    void drawDebug(agl::DrawContext*, const sead::LogicalFrameBuffer&, const sead::Viewport&) const;

    void freeResultTexture() const;

    // Fills mResultInfo from the source size and the active filter units and returns it.
    const MultiFilterResultInfo& calcResultInfo(s32 width, s32 height) const;

    // Selects whether the result texture's alpha channel is sampled or replaced with an opaque
    // value.
    void setUseTextureAlpha(bool use_texture_alpha);

    sead::TList<MultiFilterUnit*> mActiveFilterList;                       // 0x1d8
    sead::TList<MultiFilterUnit*> mInactiveFilterLists[cFilterTypeNum];    // 0x1f0
    ParameterList mFilterParamLists[cFilterTypeNum];                       // 0x298
    MultiFilterUnit* mFilterUnits[cFilterTypeNum][cFilterUnitNumPerType];  // 0x490
    mutable MultiFilterDrawContext mDrawContext;                           // 0x570
    mutable DynamicTextureCache mTextureCache;                             // 0x8e0
    mutable MultiFilterResultInfo mResultInfo;                             // 0x910

private:
    u32 _924 = 0;  // 0x924

public:
    bool mIsEnabled = true;       // 0x928
    bool mIsDebugDraw = false;    // 0x929
    bool mIsInitialized = false;  // 0x92a

    // Kept in sync with the debug texture page; cleaned up before the members are destroyed.
    DebugTexturePage* mDebugTexturePage = nullptr;  // 0x930

private:
    // Holds the "result_sampler_linear" parameter and the parameter object the filters mount
    // their parameters under.
    ParameterObj mParamObj;  // 0x938

public:
    Parameter<bool> mResultSamplerLinear;  // 0x968
    Trimming mResultSampler;               // 0x988

protected:
    bool preWrite_() const override;
    void postRead_() override;
};

KSYS_CHECK_SIZE_NX150(MultiFilter, 0xae0);

}  // namespace agl::utl
