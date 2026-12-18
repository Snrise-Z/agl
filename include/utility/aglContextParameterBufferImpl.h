#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include "KingSystem/Utils/Types.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl::utl {

class ContextParameterBufferImpl {
public:
    ContextParameterBufferImpl();
    ~ContextParameterBufferImpl();

    void initialize(s32 context_num, bool is_single, sead::Heap* heap);
    void copyParameterToAllContext(s32 index);
    void copyParameter(s32 index, const IParameterObj& obj);
    void copyParameterLerp(s32 index, const IParameterObj& obj1, const IParameterObj& obj2, f32 t);

    virtual bool preCopyParameter(s32 index, const IParameterObj* obj1, const IParameterObj* obj2,
                                  f32 t);
    virtual void postCopyParameter(s32 index, const IParameterObj* obj1, const IParameterObj* obj2,
                                   f32 t);

protected:
    /// Whether the effect is applied to the given view; a view index of -1 asks for all views.
    bool isViewEnabled(s32 view_index) const {
        return (view_index == -1 ? mViewMask : (mViewMask & (1 << view_index))) != 0;
    }

    /// Which views the effect is applied to; -1 means every view.
    s32 mViewMask;                             // 0x08
    s32 mContextNum;                           // 0x0c
    s32 mNum;                                  // 0x10
    bool mIsSingle;                            // 0x14
    s32 mMask;                                 // 0x18
    sead::Buffer<IParameterObj> mContextObjs;  // 0x20
};

KSYS_CHECK_SIZE_NX150(ContextParameterBufferImpl, 0x30);

}  // namespace agl::utl
