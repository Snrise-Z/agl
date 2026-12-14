#include "lyr/aglRenderer.h"

#include "lyr/aglLayer.h"

namespace agl::lyr {

SEAD_SINGLETON_DISPOSER_IMPL(Renderer)

// NON_MATCHING: the compiler merges the zero stores and schedules the constant materialization
// differently; the same fields are initialized.
Renderer::CreateArg::CreateArg()
    : mNumDisplays(2), mNumLayers(0x20), mField030(0x20), mDLBufferSize(0x400000),
      mDLBufferSize2(0x100000), mDLBufferCount(2), mFlags(0), mField050(0),
      mFrameBuffers{nullptr, nullptr} {
    mDisplaySize[0] = sead::Vector2i(1280, 720);
    mDisplaySize[1] = sead::Vector2i(1280, 720);
    mDisplayPosition[0] = sead::Vector2i(1280, 720);
    mDisplayPosition[1] = sead::Vector2i(1280, 720);
}

Renderer::CreateArg::~CreateArg() {}

void Renderer::CreateArg::setDisplayInfo(s32 index, const sead::Vector2i& size,
                                         const sead::Vector2i& position) {
    index = u32(index) < 2 ? index : 0;
    mDisplaySize[index] = size;
    mDisplayPosition[index] = position;
}

}  // namespace agl::lyr
