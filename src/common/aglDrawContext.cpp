#include "common/aglDrawContext.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "common/aglDisplayList.h"
#include "driver/aglNVNMgr.h"

namespace agl {

DrawContext::DrawContext()
    : mCommandBuffer(nullptr), mBoundRenderBuffer(nullptr), mFlag(),
      mShaderMode(static_cast<ShaderMode>(4)), mForceShaderModeChange(0), mTextureDirty(0) {
    getCommandBuffer()->ToData()->pNvnCommandBuffer =
        driver::NVNMgr::instance()->mDefaultNVNCommandBuffer;
}

DrawContext::~DrawContext() {
    if (mFlag.isOn(cFlagTemporaryCommandBuffer)) {
        mCommandBuffer->endDisplayList();
        if (mCommandBuffer->isValid())
            mCommandBuffer->callDirect(this);
        if (mFlag.isOn(cFlagTemporaryCommandBuffer))
            driver::NVNMgr::instance()->mCriticalSection3.unlock();
        mFlag.reset(cFlagTemporaryCommandBuffer);
    }
}

void DrawContext::setCommandBuffer(DisplayList* buffer) {
    mCommandBuffer = buffer;
    if (buffer != nullptr) {
        getCommandBuffer()->ToData()->pNvnCommandBuffer = &mNVNCommandBuffer;
        buffer->mCommandBuffer = &mNVNCommandBuffer;
    } else {
        getCommandBuffer()->ToData()->pNvnCommandBuffer =
            driver::NVNMgr::instance()->mDefaultNVNCommandBuffer;
    }
}

void DrawContext::flushCommandBuffer() {
    mCommandBuffer->endDisplayList();
    if (mCommandBuffer->isValid())
        mCommandBuffer->callDirect(this);
    if (mFlag.isOn(cFlagTemporaryCommandBuffer))
        driver::NVNMgr::instance()->mCriticalSection3.unlock();
    mFlag.reset(cFlagTemporaryCommandBuffer);
}

void DrawContext::setBoundRenderBuffer(const RenderBuffer* buffer) {
    mBoundRenderBuffer = buffer;
}

void DrawContext::barrierTexture(u32 flags) {
    if (flags == 0)
        return;

    // The agl barrier reasons are packed differently from the NVN barrier bits; bit 2 becomes the
    // NVN indirect data bit. A texture invalidation is always requested.
    const u32 barrier = NVN_BARRIER_INVALIDATE_TEXTURE_BIT | (flags & 0x3) | ((flags & 0x4) << 1);
    nvnCommandBufferBarrier(getCommandBuffer()->ToData()->pNvnCommandBuffer, barrier);
    mTextureDirty = 0;
}

void DrawContext::barrierShader(u32 flags) {
    if (flags == 0)
        return;

    driver::NVNMgr::instance()->nvnCommandBufferBarrier_Shader(this, (flags & 0x8) != 0);
}

bool DrawContext::isTextureDirty(u32 unused, s32 index) const {
    return (1ULL << (index & 0x3f)) & mTextureDirty;
}

void DrawContext::setTextureDirty(s32 index) {
    mTextureDirty |= 1ULL << (index & 0x3f);
}

void DrawContext::changeShaderMode(ShaderMode mode, ShaderOptimizeType) {
    mShaderMode = mode;
}

void DrawContext::setCommandBufferTemporary() {
    driver::NVNMgr::instance()->mCriticalSection3.lock();

    driver::NVNMgr* mgr = driver::NVNMgr::instance();
    mCommandBuffer = &mgr->mDisplayList;
    getCommandBuffer()->ToData()->pNvnCommandBuffer = &mNVNCommandBuffer;
    mgr->mDisplayList.mCommandBuffer = &mNVNCommandBuffer;
    mgr->mDisplayList.beginDisplayList();
    mFlag.set(cFlagTemporaryCommandBuffer);
}

}  // namespace agl
