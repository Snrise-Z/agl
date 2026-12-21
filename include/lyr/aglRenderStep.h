#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>

#include "KingSystem/Utils/Types.h"
#include "lyr/aglDrawMethod.h"

namespace agl::lyr {

/// A sorted set of draw methods for one render step of a layer.
class RenderStep : public sead::hostio::Node {
    friend class Layer;

public:
    /// Flags of mFlags.
    enum Flag : u32 {
        /// The render step is drawn by Layer::drawRenderStep_.
        Flag_Enabled = 1 << 0,
    };

    RenderStep();
    virtual ~RenderStep() = default;

    void calc();
    bool pushBack(DrawMethod* method);
    s32 removeByObject(const void* object);

private:
    sead::PtrArray<DrawMethod> mDrawMethods;  // 0x08
    DrawMethod* mBuffer[0x100];               // 0x18
    u32 mFlags;                               // 0x818
};
KSYS_CHECK_SIZE_NX150(RenderStep, 0x820);

}  // namespace agl::lyr
