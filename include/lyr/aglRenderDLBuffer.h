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

private:
    u8 _0[0x100];            // 0x000
    s32 mRenderDLNum;        // 0x100
    u32 mField104;           // 0x104
    RenderDL* mRenderDLs;    // 0x108
    u8 _110[0x130 - 0x110];  // 0x110
};
KSYS_CHECK_SIZE_NX150(RenderDLBuffer, 0x130);

}  // namespace agl::lyr
