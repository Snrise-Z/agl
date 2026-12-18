#include "utility/aglContextParameterBufferImpl.h"

namespace agl::utl {

ContextParameterBufferImpl::ContextParameterBufferImpl()
    : mViewMask(0), mContextNum(0), mNum(0), mIsSingle(true), mMask(0), mContextObjs() {}

ContextParameterBufferImpl::~ContextParameterBufferImpl() {
    mContextObjs.freeBuffer();
}

bool ContextParameterBufferImpl::preCopyParameter(s32, const IParameterObj*, const IParameterObj*,
                                                  f32) {
    return true;
}

void ContextParameterBufferImpl::postCopyParameter(s32, const IParameterObj*, const IParameterObj*,
                                                   f32) {}

// NON_MATCHING: instruction scheduling differs; the same values are computed and stored, but the
// store of the context/mask fields is ordered differently.
void ContextParameterBufferImpl::initialize(s32 context_num, bool is_single, sead::Heap* heap) {
    mIsSingle = is_single;
    const s32 num = is_single ? 1 : context_num;
    mViewMask = -1;
    mContextNum = context_num;
    mNum = num;
    mMask = is_single ? 0 : -1;

    if (num > 0)
        mContextObjs.tryAllocBuffer(num, heap);
}

// NON_MATCHING: register allocation for `index` differs (two equivalent copies are used in the
// opposite order); the code is otherwise identical.
void ContextParameterBufferImpl::copyParameterToAllContext(s32 index) {
    if (mIsSingle)
        return;
    if (mNum <= 0)
        return;

    for (s32 i = 0; i < mNum; ++i) {
        if (i == index)
            continue;

        if (preCopyParameter(i, &mContextObjs[index], nullptr, 0.0f)) {
            mContextObjs[i].copy(mContextObjs[index]);
            postCopyParameter(i, &mContextObjs[index], nullptr, 0.0f);
        }
    }
}

void ContextParameterBufferImpl::copyParameter(s32 index, const IParameterObj& obj) {
    if (!preCopyParameter(index, &obj, nullptr, 0.0f))
        return;

    mContextObjs[mMask & index].copy(obj);
    postCopyParameter(index, &obj, nullptr, 0.0f);
}

void ContextParameterBufferImpl::copyParameterLerp(s32 index, const IParameterObj& obj1,
                                                   const IParameterObj& obj2, f32 t) {
    if (!preCopyParameter(index, &obj1, &obj2, t))
        return;

    mContextObjs[mMask & index].copyLerp(obj1, obj2, t);
    postCopyParameter(index, &obj1, &obj2, t);
}

}  // namespace agl::utl
