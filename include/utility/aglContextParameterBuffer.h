#pragma once

#include <basis/seadTypes.h>

#include "utility/aglContextParameterBufferImpl.h"

namespace sead {
class Heap;
}

namespace agl::utl {

/// Owns the parameter objects and the context data of one post effect.
///
/// P is the parameter object type of the effect T and is inherited so that the effect itself is
/// a parameter object. T declares its buffers itself (the context type is nested in T), this base
/// allocates and frees them for every post effect.
template <typename T, typename P>
class ContextParameterBuffer : public ContextParameterBufferImpl, public P {
public:
    virtual ~ContextParameterBuffer();

    void initializeContextParameterBuffer(s32 context_num, bool is_single, sead::Heap* heap);
};

template <typename T, typename P>
ContextParameterBuffer<T, P>::~ContextParameterBuffer() {
    T* const effect = static_cast<T*>(this);

    effect->mContexts.freeBuffer();
    effect->mContextParameters.freeBuffer();
    effect->mParameterBuffer.freeBuffer();
}

// NON_MATCHING: every effect allocates the same buffers and initializes the same contexts; the
// bloom instantiation differs only in register allocation, instruction scheduling and the width of
// the stores chosen for the context state, and the depth of field instantiation only in the layout
// of the loop that fills mContextParameters (the parameter object it inherits is copied into a
// register before the loop instead of in the branch that selects it). Both compute and store the
// same values.
template <typename T, typename P>
void ContextParameterBuffer<T, P>::initializeContextParameterBuffer(s32 context_num, bool is_single,
                                                                    sead::Heap* heap) {
    T* const effect = static_cast<T*>(this);
    // There is nothing to interpolate with fewer than two contexts, so the parameters are single.
    const bool single = is_single | (!is_single & (context_num < 2));
    ContextParameterBufferImpl::initialize(context_num, single, heap);

    if (mContextNum > 0)
        effect->mContexts.tryAllocBuffer(mContextNum, heap);

    // Every effect allocates its own type-specific buffers per context, and needs the context
    // themselves for that, so each context initializes itself.
    for (auto& context : effect->mContexts)
        context.initialize(heap);

    if (!single && mNum > 1)
        effect->mParameterBuffer.tryAllocBuffer(mNum - 1, heap);

    if (mNum > 0)
        effect->mContextParameters.tryAllocBuffer(mNum, heap);

    // The first parameter object is the one the effect inherits, the others live in the buffer.
    for (s32 i = 0; i < mNum; ++i) {
        effect->mContextParameters[i] =
            i == 0 ? static_cast<P*>(this) : &effect->mParameterBuffer[i - 1];
        effect->mContextParameters[i]->initialize(&mContextObjs[i], heap);
    }
}

}  // namespace agl::utl
