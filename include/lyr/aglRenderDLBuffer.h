#pragma once

#include <basis/seadTypes.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Utils/Types.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::lyr {

class RenderDL;

/// A buffer holding a pool of render display lists.
class RenderDLBuffer {
public:
    RenderDLBuffer();
    ~RenderDLBuffer();

    void initialize(u64 size1, u64 size2, s32 capacity, s32 display_index, sead::Heap* heap1,
                    sead::Heap* heap2);
    void clear(bool invalidate);
    s32 begin(DrawContext* drawContext, const sead::SafeString& name, s32 index);
    RenderDL* end(DrawContext* drawContext, s32 index);

    /// The display list that the display lists recorded with begin()/end() belong to; the index
    /// advances every time clear() is called with an invalidated buffer.
    s32 getDisplayListIndex() const { return mDisplayListIndex; }

private:
    u8 _0[0x100];          // 0x000
    s32 mRenderDLNum;      // 0x100
    u32 mField104;         // 0x104
    RenderDL* mRenderDLs;  // 0x108
    /// The number of display lists the index cycles through.
    u8 mDisplayListNum;  // 0x110
    /// The display list that the next recorded display list belongs to.
    u8 mDisplayListIndex;    // 0x111
    u8 _112[0x130 - 0x112];  // 0x112
};
KSYS_CHECK_SIZE_NX150(RenderDLBuffer, 0x130);

}  // namespace agl::lyr
