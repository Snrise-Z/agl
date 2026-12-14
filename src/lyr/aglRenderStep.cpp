#include "lyr/aglRenderStep.h"

#include "detail/aglRootNode.h"
#include "lyr/aglDrawMethod.h"

namespace agl::lyr {

RenderStep::RenderStep() {
    mDrawMethods.setBuffer(0x100, mBuffer);
    mFlags = 1;
    detail::RootNode::setNodeMeta(this, "Icon = IN");
}

RenderStep::~RenderStep() {}

// NON_MATCHING: the compiler restructures the bidirectional bubble sort's loop-exit comparison
// (equality instead of less-or-equal) and orders the swaps differently; the sorted result is
// identical.
void RenderStep::calc() {
    mDrawMethods.sort(DrawMethod::compare);
}

bool RenderStep::pushBack(DrawMethod* method) {
    for (DrawMethod& m : mDrawMethods) {
        if (&m == method)
            return false;
    }

    if (!mDrawMethods.isFull())
        mDrawMethods.pushBack(method);

    return true;
}

// NON_MATCHING: the compiler strength-reduces the element traversal to an index-based loop instead
// of the original pointer-based one; the same elements are removed.
s32 RenderStep::removeByObject(const void* object) {
    s32 num_removed = 0;
    for (s32 i = 0; i < mDrawMethods.size(); ++i) {
        if (mDrawMethods.unsafeAt(i) == object) {
            mDrawMethods.erase(i);
            ++num_removed;
            --i;
        }
    }
    return num_removed;
}

}  // namespace agl::lyr
