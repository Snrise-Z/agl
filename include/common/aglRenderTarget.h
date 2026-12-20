#pragma once

#include <cstring>
#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <thread/seadAtomic.h>
#include <thread/seadThread.h>
#include <time/seadTickSpan.h>

#include "common/aglGPUMemAddr.h"
#include "common/aglTextureData.h"

namespace agl {

class DrawContext;
class RenderBuffer;

namespace lyr {
class RenderDisplay;
}  // namespace lyr

/// A texture that is rendered into, together with the array slice and mip level the GPU reads it
/// at. Color and depth render targets share the registers and the pending texture view state, so
/// the common part lives in this base of the target class Derived.
template <typename Derived>
class RenderTarget : public TextureData {
public:
    /// Change flags of the pending texture view state. The highest bit marks the registers as
    /// being updated, so a thread that finds it already set waits for the update to finish.
    enum Flag {
        cFlagMipLevel = 1 << 0,
        cFlagArraySlice = 1 << 1,
        cFlagTexture = 1 << 2,
        cFlagHiZBuffer = 1 << 3,
        cFlagLock = 1 << 31,
    };

    /// Applies the pending texture view changes to the NVN texture view registers and clears them.
    void applyPendingRegs_() {
        const u32 flags = mFlags.fetchOr(cFlagLock);
        if (flags & ~cFlagLock) {
            if (flags & cFlagLock) {
                while (mFlags.load() & cFlagLock)
                    sead::Thread::sleep(sead::TickSpan::makeFromMicroSeconds(1));
            } else {
                static_cast<const Derived*>(this)->initRegs_(flags);
            }
        }
        mFlags.exchange(0);
    }

    /// Copies the given texture data into this render target and marks the texture as changed.
    /// Also updates the array slice and mip level when they differ from the current ones.
    void applyTextureData(const TextureData& texture, u32 mip_level, u32 array_slice) {
        memcpy(this, &texture, cTrivialFieldSize);
        driver::NVNtexture_& dst = mTexture;
        dst = texture.mTexture;
        mDebugLabel = texture.mDebugLabel;

        mFlags.fetchOr(cFlagTexture);
        setArraySlice(array_slice);
        setMipLevel(mip_level);

        static_cast<Derived*>(this)->onApplyTextureData_();
    }

    /// Applies the texture data while keeping the render target's current array slice and mip
    /// level.
    void applyTextureData(const TextureData& texture) {
        applyTextureData(texture, mMipLevel, mArraySlice);
    }

    /// Replaces the whole render target state with the state of another target and leaves every
    /// register pending, so the texture view is rebuilt before the target is used again.
    void applyRenderTarget(const RenderTarget& target) {
        TextureData::operator=(target);
        mFlags.exchange(~static_cast<u32>(cFlagLock));
        mArraySlice = target.mArraySlice;
        mMipLevel = target.mMipLevel;
        mFlags2 = target.mFlags2;
        mZCullStorageSize = target.mZCullStorageSize;
        mZCullSaveRestoreAlignment = target.mZCullSaveRestoreAlignment;
        mHiZAddr = target.mHiZAddr;
        mTextureView = target.mTextureView;
    }

    /// Replaces the hierarchical Z buffer of the target and marks it as changed.
    void setHiZBuffer(const GPUMemAddrBase& hi_z_addr) {
        if (mHiZAddr != hi_z_addr) {
            mHiZAddr = hi_z_addr;
            mFlags.fetchOr(cFlagHiZBuffer);
        }
    }

    /// Returns whether the target has a hierarchical Z buffer.
    bool hasHiZBuffer() const { return mHiZAddr.isValid(); }

    /// The array slice the texture view of the render target points at.
    u32 getArraySlice() const { return mArraySlice; }
    /// The mip level the texture view of the render target points at.
    u32 getMipLevel() const { return mMipLevel; }

    /// Selects the array slice the texture view of the render target points at.
    void setArraySlice(u32 array_slice) {
        if (mArraySlice != array_slice) {
            mFlags.fetchOr(cFlagArraySlice);
            mArraySlice = static_cast<u16>(array_slice);
        }
    }

    /// Selects the mip level the texture view of the render target points at.
    void setMipLevel(u32 mip_level) {
        if (mMipLevel != mip_level) {
            mFlags.fetchOr(cFlagMipLevel);
            mMipLevel = static_cast<u8>(mip_level);
        }
    }

protected:
    friend class RenderBuffer;
    friend class lyr::RenderDisplay;

    RenderTarget()
        : mFlags(0xff), mArraySlice(0), mMipLevel(0), mFlags2(0), mZCullStorageSize(0),
          mZCullSaveRestoreAlignment(0x800) {
        nvnTextureViewSetDefaults(&mTextureView);
    }

    RenderTarget(u32 mip_level, u32 array_slice)
        : mFlags(0xff), mArraySlice(static_cast<u16>(array_slice)),
          mMipLevel(static_cast<u8>(mip_level)), mFlags2(0), mZCullStorageSize(0),
          mZCullSaveRestoreAlignment(0x800) {
        nvnTextureViewSetDefaults(&mTextureView);
    }

    sead::Atomic<u32> mFlags;        // 0x128
    u16 mArraySlice;                 // 0x12c
    u8 mMipLevel;                    // 0x12e
    u8 mFlags2;                      // 0x12f: bit 0 marks a 2D array surface
    u32 mZCullStorageSize;           // 0x130
    u32 mZCullSaveRestoreAlignment;  // 0x134
    /// The hierarchical Z buffer of the target, or an empty address when HiZ is disabled.
    GPUMemAddrBase mHiZAddr;              // 0x138
    mutable NVNtextureView mTextureView;  // 0x150
};

class RenderTargetColor : public RenderTarget<RenderTargetColor> {
public:
    RenderTargetColor();
    RenderTargetColor(const TextureData&, u32, u32);
    ~RenderTargetColor();

    void onApplyTextureData_();
    void initRegs_(u32) const;
    void invalidateGPUCache(DrawContext* draw_context) const;
    void expandAuxBuffer(DrawContext* draw_context) const;

private:
    friend class TextureData;
};

class RenderTargetDepth : public RenderTarget<RenderTargetDepth> {
public:
    RenderTargetDepth();
    RenderTargetDepth(const TextureData&, u32, u32);
    ~RenderTargetDepth();

    void onApplyTextureData_();
    void initRegs_(u32) const;
    void invalidateGPUCache(DrawContext* draw_context) const;
    void expandHiZBuffer(DrawContext* draw_context) const;
    void expandHiZBufferAllSlice(DrawContext* draw_context) const;

private:
    friend class TextureData;
};

static_assert(sizeof(RenderTargetColor) == 0x178, "agl::RenderTargetColor size mismatch");
static_assert(sizeof(RenderTargetDepth) == 0x178, "agl::RenderTargetDepth size mismatch");

}  // namespace agl
