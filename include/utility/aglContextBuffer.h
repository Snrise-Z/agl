#pragma once

#include <basis/seadNew.h>
#include <basis/seadTypes.h>
#include <container/seadBuffer.h>

namespace sead {
class Heap;
}

namespace agl::utl {

/// The per-context data buffer of one post effect.
///
/// The type of an effect's context is nested in the effect itself, which is still incomplete while
/// the effect's parameter base is instantiated, so the context type cannot be a template argument
/// of the buffer. The effect supplies it to the accessors instead, which keeps the layout of
/// sead::Buffer.
class ContextBuffer {
public:
    ContextBuffer() : mSize(0), mBuffer(nullptr) {}

    template <typename Context>
    bool tryAllocBuffer(s32 size, sead::Heap* heap) {
        SEAD_ASSERT(mBuffer == nullptr);
        if (size > 0) {
            Context* buffer = new (heap, sizeof(void*), std::nothrow) Context[size];
            if (buffer) {
                mSize = size;
                mBuffer = buffer;
                return true;
            }
            return false;
        }
        return false;
    }

    template <typename Context>
    void freeBuffer() {
        if (mBuffer) {
            // Release through a sead::Buffer of the element type so that the elements are
            // destroyed exactly like one.
            sead::Buffer<Context> buffer(mSize, static_cast<Context*>(mBuffer));
            buffer.freeBuffer();
            mBuffer = nullptr;
            mSize = 0;
        }
    }

    template <typename Context>
    Context* getBufferPtr() const {
        return static_cast<Context*>(mBuffer);
    }

    template <typename Context>
    sead::Buffer<Context> getBuffer() const {
        return sead::Buffer<Context>(mSize, static_cast<Context*>(mBuffer));
    }

    s32 size() const { return mSize; }

private:
    s32 mSize;      // 0x0
    void* mBuffer;  // 0x8
};

static_assert(sizeof(ContextBuffer) == 0x10);

}  // namespace agl::utl
