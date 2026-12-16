#pragma once

#include <basis/seadTypes.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include "KingSystem/Graphics/aglOcclusionQuery.h"
#include "KingSystem/Utils/Types.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglAtomicPtrArray.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace cull {

/// Draws the occlusion queries of every view: it renders each query into a view specific buffer
/// and reports the GPU counters so the next frame can tell which queries were visible.
class OcclusionQueryDrawer : public sead::hostio::Node {
public:
    OcclusionQueryDrawer();
    ~OcclusionQueryDrawer();

    void initialize(s32 numViews, s32 queryNumMax, sead::Heap* heap);
    void clear();
    void calc();
    void calcView(s32 viewIndex, const sead::Matrix34f& view, const sead::Matrix44f& proj);
    void draw(DrawContext* drawContext, s32 viewIndex) const;
    void draw_(DrawContext* drawContext, s32 viewIndex, bool isCounter) const;
    void drawDebug(DrawContext* drawContext, s32 viewIndex) const;

private:
    /// The per-view data of the drawer: the matrix the queries are tested against and the uniform
    /// block the queries are rendered with.
    class ViewData {
    public:
        sead::Matrix44f mMatrix;   // 0x00
        sead::Vector3f mPosition;  // 0x40
        UniformBlock mBlock;       // 0x50
    };
    KSYS_CHECK_SIZE_NX150(ViewData, 0xc8);

    /// Bits of mFlag. The drawer only does anything while Flag_Enable is set, Flag_Draw enables
    /// the occlusion query draw and Flag_DrawDebug the debug draw.
    enum Flag {
        Flag_Enable = 1 << 0,
        Flag_Draw = 1 << 1,
        Flag_DrawDebug = 1 << 2,
        Flag_Visible = 1 << 3,
    };

    u32 mFlag;                                     // 0x08
    utl::AtomicPtrArray<OcclusionQuery> mQueries;  // 0x10
    UniformBlock mBlock;                           // 0x20
    u32 mNumViews;                                 // 0x98
    ViewData* mViewData;                           // 0xa0
    f32 mPointSize;                                // 0xa8
    s32 mQueryStride;                              // 0xac
    u8 mFrameIndex;                                // 0xb0
};
KSYS_CHECK_SIZE_NX150(OcclusionQueryDrawer, 0xb8);

}  // namespace cull
}  // namespace agl
