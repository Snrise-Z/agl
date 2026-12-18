#pragma once

#include <nvn/nvn.h>
#include <container/seadPtrArray.h>
#include <gfx/nin/seadGraphicsNvn.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadBitFlag.h>
#include <prim/seadDelegate.h>
#include <prim/seadSafeString.h>
#include <thread/seadAtomic.h>
#include <thread/seadCriticalSection.h>
#include "common/aglDisplayList.h"
#include "common/aglGPUCommon.hpp"
#include "common/aglShaderEnum.h"
#include "common/aglShaderLocation.h"
#include "common/aglTextureData.h"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl {
class DrawContext;
}

namespace agl::driver {

class NVNtexture_;

class NVNMgr : public GraphicsDriverMgr {
    friend class agl::DrawContext;

public:
    // GPU cache invalidated by nvnCommandBufferBarrier.
    enum Barrier {
        Barrier_Texture = 0,
        Barrier_Shader = 1,
    };

    NVNMgr();
    ~NVNMgr() override;

    static NVNMgr* createInstance(sead::Heap* heap);
    static NVNMgr* instance() { return static_cast<NVNMgr*>(GraphicsDriverMgr::sInstance); }

    static NVNshaderStage getNVNshaderStage(ShaderType type);

    void initialize(sead::Heap* heap, sead::Heap* debug_heap);
    void nvnMemoryPoolInitialize(NVNmemoryPool* pool, const NVNmemoryPoolBuilder* builder);
    void setMemoryPoolSettingTexture(sead::BitFlag<u32>* flags) const;

    u32 getTextureFlags(bool compressible, bool minimal_layout, NVNformat format) const;

    u32 registerTexture(const NVNtexture* texture, const NVNtextureView* texture_view,
                        const char* name);
    bool releaseTexture(u32 texture_id);
    bool countupTexture(u32 texture_id);
    static bool isEqual(const NVNtexture& lhs, const NVNtexture& rhs);

    u32 registerSampler(const NVNsampler* sampler, const char* name);
    bool releaseSampler(u32 sampler_id);
    bool countupSampler(u32 sampler_id);
    bool isEqual(u32 sampler_id, const NVNsampler& sampler) const;

    void waitDrawDone(agl::DrawContext* draw_context) const override;
    void clearCompressedFrameBufferColor(agl::DrawContext* draw_context,
                                         const agl::TextureData& texture);
    void clearCompressedFrameBufferDepth(agl::DrawContext* draw_context,
                                         const agl::TextureData& texture);

    void toTile(agl::TextureData* texture);
    void toLinearSync(GPUMemVoidAddr addr, const agl::TextureData& texture);
    void invalidateGPUCacheColor(agl::DrawContext* draw_context, s32 texture_index) const;
    void invalidateGPUCacheDepth(agl::DrawContext* draw_context, s32 texture_index) const;

    void nvnCommandBufferBindTexture(agl::DrawContext* draw_context, u64 texture,
                                     const agl::ShaderLocation& location, s32 index);
    void nvnCommandBufferBindImage(agl::DrawContext* draw_context, u64 image,
                                   const agl::ShaderLocation& location, s32 index);
    void nvnCommandBufferBarrier(agl::DrawContext* draw_context, Barrier barrier);
    void nvnCommandBufferBarrier_Shader(agl::DrawContext* draw_context, bool enable);

    void enableTiledCaching(agl::DrawContext* draw_context, u32 tile_width, u32 tile_height) const;
    void disableTiledCaching(agl::DrawContext* draw_context) const;
    void beginTiledCachingDebug(agl::DrawContext* draw_context) const;
    void endTiledCachingDebug(agl::DrawContext* draw_context) const;

private:
    friend class NVNtexture_;

    // A sampler table entry: the NVN sampler object followed by agl bookkeeping. Note that the SDK
    // header currently declares NVNsampler as 0x30 bytes even though the real object is 0x60 bytes
    // long, hence the explicit padding.
    struct alignas(8) SamplerTableEntry {
        NVNsampler mSampler;  // 0x00
        u8 _30[0x30];         // 0x30
        u16 mRefCount;        // 0x60
        u16 mHash;            // 0x62
        u8 mRegistered;       // 0x64
    };
    static_assert(sizeof(SamplerTableEntry) == 0x68);

    struct TextureTableEntry {
        sead::Atomic<s32> mRefCount;  // 0x00
        u32 _4;                       // 0x04
        u32 _8;                       // 0x08
        u32 _c;                       // 0x0c
        sead::Atomic<u32> mFlags;     // 0x10
        u32 _14;                      // 0x14
    };
    static_assert(sizeof(TextureTableEntry) == 0x18);

    s32 registerSampler_(s32 index, const NVNsampler* sampler, u32 hash);
    s32 registerTexture_(s32 index, const NVNtexture* texture, const NVNtextureView* texture_view,
                         const char* name);
    void debugCallback_(const sead::GraphicsNvn::NvnDebugCallbackParam& param);

    NVNcommandBuffer* mDefaultNVNCommandBuffer;  // 0x48
    u32 mVersion;                                // 0x50
public:
    sead::CriticalSection mCriticalSection;  // 0x58
private:
    sead::CriticalSection mCriticalSection1;  // 0x98
    sead::CriticalSection mCriticalSection2;  // 0xd8
    sead::CriticalSection mCriticalSection3;  // 0x118
    s32 mSamplerNum;                          // 0x158
    SamplerTableEntry* mSamplerTable;         // 0x160
    u16 mSamplerIdBase;                       // 0x168
    u16 mSamplerIndex;                        // 0x16a
    sead::PtrArrayImpl mRegisteredSamplers;   // 0x170
    s32 mTextureNum;                          // 0x180
    TextureTableEntry* mTextureTable;         // 0x188
    u16 mTextureIdBase;                       // 0x190
    sead::Atomic<u32> mTextureHash;           // 0x194
    u16 mActiveSamplerNum;                    // 0x198
    sead::Atomic<u32> mActiveTextureNum;      // 0x19c
    agl::DisplayList mDisplayList;            // 0x1a0
    u32 _400;                                 // 0x400
    u32 _404;                                 // 0x404
    u32 _408;                                 // 0x408
    u32 _40c;                                 // 0x40c
    u32 _410;                                 // 0x410
    u32 _414;                                 // 0x414
    sead::Delegate1<NVNMgr, const sead::GraphicsNvn::NvnDebugCallbackParam&>
        mDebugCallbackDelegate;       // 0x418
    sead::FixedSafeString<64> mName;  // 0x438
    void* _490;                       // 0x490
    void* _498;                       // 0x498
    void* _4a0;                       // 0x4a0
    u16 mTileWidth;                   // 0x4a8
    u16 mTileHeight;                  // 0x4aa
    sead::FixedSafeString<128> _4b0;  // 0x4b0
};

static_assert(sizeof(NVNMgr) == 0x548);

}  // namespace agl::driver
