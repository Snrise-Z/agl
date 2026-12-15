#pragma once

#include <nvn/nvn.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadBitFlag.h>
#include <thread/seadCriticalSection.h>
#include "common/aglGPUCommon.hpp"
#include "common/aglShaderEnum.h"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl {
class TextureData;
}

namespace agl::driver {

class NVNMgr : public GraphicsDriverMgr {
public:
    NVNMgr();
    ~NVNMgr() override;

    static NVNMgr* createInstance(sead::Heap* heap);
    static NVNMgr* instance() { return static_cast<NVNMgr*>(GraphicsDriverMgr::sInstance); }

    static NVNshaderStage getNVNshaderStage(ShaderType type);

    void nvnMemoryPoolInitialize(NVNmemoryPool* pool, const NVNmemoryPoolBuilder* builder);
    void setMemoryPoolSettingTexture(sead::BitFlag<u32>* flags) const;

    u32 registerTexture(const NVNtexture* texture, const NVNtextureView* texture_view,
                        const char* name);
    void releaseTexture(u32 texture_id);

    void toLinearSync(GPUMemVoidAddr addr, const TextureData& texture);
    void invalidateGPUCacheColor(agl::DrawContext* draw_context, s32 texture_index) const;

    void initialize(sead::Heap* heap, sead::Heap* debug_heap);

private:
    u64 _48;       // 0x48
    u32 mVersion;  // 0x50

public:
    sead::CriticalSection mCriticalSection;  // 0x58
};

// TODO: need sead::Graphics reversing...
// static_assert(sizeof(NVNMgr) == 0x548);

}  // namespace agl::driver
