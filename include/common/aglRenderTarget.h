#pragma once

#include <thread/seadAtomic.h>
#include <thread/seadThread.h>
#include <time/seadTickSpan.h>

#include "common/aglTextureData.h"

namespace agl {

class DrawContext;

class RenderTargetColor : public TextureData {
public:
    RenderTargetColor();
    RenderTargetColor(const TextureData&, u32, u32);
    ~RenderTargetColor();

    void onApplyTextureData_();
    void initRegs_(u32) const;
    void invalidateGPUCache(DrawContext* draw_context) const;

    /// Applies the pending texture view changes to the NVN texture view registers and clears them.
    /// The highest bit of the change flags marks the registers as being updated, so a thread that
    /// finds it already set waits for the update to finish instead.
    void applyPendingRegs_() {
        const u32 flags = mFlags.fetchOr(0x80000000);
        if (flags & 0x7fffffff) {
            if (flags & 0x80000000) {
                while (mFlags.load() & 0x80000000)
                    sead::Thread::sleep(sead::TickSpan::makeFromMicroSeconds(1));
            } else {
                initRegs_(flags);
            }
        }
        mFlags.exchange(0);
    }

    /// Copies the given texture data into this render target and marks the texture as changed.
    /// Also updates the array slice and mip level when they differ from the current ones.
    void applyTextureData(const TextureData& texture, u32 mip_level, u32 array_slice) {
        memcpy(this, &texture, 0x57);
        mTexture = texture.mTexture;
        mDebugLabel = texture.mDebugLabel;

        mFlags.fetchOr(4);
        if (mArraySlice != array_slice) {
            mFlags.fetchOr(2);
            mArraySlice = static_cast<u16>(array_slice);
        }
        if (mMipLevel != mip_level) {
            mFlags.fetchOr(1);
            mMipLevel = static_cast<u8>(mip_level);
        }

        onApplyTextureData_();
    }
    /// Selects the array slice the texture view of the render target points at.
    void setArraySlice(u32 array_slice) {
        if (mArraySlice != array_slice) {
            mFlags.fetchOr(2);
            mArraySlice = static_cast<u16>(array_slice);
        }
    }
    /// Selects the mip level the texture view of the render target points at.
    void setMipLevel(u32 mip_level) {
        if (mMipLevel != mip_level) {
            mFlags.fetchOr(1);
            mMipLevel = static_cast<u8>(mip_level);
        }
    }

    /// Applies the texture data while keeping the render target's current array slice and mip
    /// level.
    void applyTextureData(const TextureData& texture) {
        applyTextureData(texture, mMipLevel, mArraySlice);
    }

private:
    sead::Atomic<u32> mFlags;  // 0x128
    u16 mArraySlice;           // 0x12c
    u8 mMipLevel;              // 0x12e
    u8 _12f;                   // 0x12f
    u32 _130;
    u32 _134;
    void* _138;
    void* _140;
    void* _148;
    void* _150;
    void* _158;
    void* _160;
    void* _168;
    void* _170;

    friend class TextureData;
};

class RenderTargetDepth : public TextureData {
public:
    RenderTargetDepth();
    RenderTargetDepth(const TextureData&, u32, u32);
    ~RenderTargetDepth();

    void onApplyTextureData_();
    void initRegs_(u32) const;

    /// Applies the pending texture view changes to the NVN texture view registers and clears them.
    /// The highest bit of the change flags marks the registers as being updated, so a thread that
    /// finds it already set waits for the update to finish instead.
    void applyPendingRegs_() {
        const u32 flags = mFlags.fetchOr(0x80000000);
        if (flags & 0x7fffffff) {
            if (flags & 0x80000000) {
                while (mFlags.load() & 0x80000000)
                    sead::Thread::sleep(sead::TickSpan::makeFromMicroSeconds(1));
            } else {
                initRegs_(flags);
            }
        }
        mFlags.exchange(0);
    }

    /// Copies the given texture data into this render target and marks the texture as changed.
    /// Also updates the array slice and mip level when they differ from the current ones.
    void applyTextureData(const TextureData& texture, u32 mip_level, u32 array_slice) {
        memcpy(this, &texture, 0x57);
        mTexture = texture.mTexture;
        mDebugLabel = texture.mDebugLabel;

        mFlags.fetchOr(4);
        if (mArraySlice != array_slice) {
            mFlags.fetchOr(2);
            mArraySlice = static_cast<u16>(array_slice);
        }
        if (mMipLevel != mip_level) {
            mFlags.fetchOr(1);
            mMipLevel = static_cast<u8>(mip_level);
        }

        onApplyTextureData_();
    }
    /// Applies the texture data while keeping the render target's current array slice and mip
    /// level.
    void applyTextureData(const TextureData& texture) {
        applyTextureData(texture, mMipLevel, mArraySlice);
    }

private:
    sead::Atomic<u32> mFlags;  // 0x128
    u16 mArraySlice;           // 0x12c
    u8 mMipLevel;              // 0x12e
    u8 _12f;                   // 0x12f
    u32 _130;
    u32 _134;
    void* _138;
    void* _140;
    void* _148;
    u8 _150[0x178 - 0x150];
};

}  // namespace agl
