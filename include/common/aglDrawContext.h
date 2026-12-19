#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include <gfx/seadDrawContext.h>
#include <prim/seadBitFlag.h>
#include <prim/seadRuntimeTypeInfo.h>
#include <thread/seadCriticalSection.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglShaderEnum.h"

namespace gsys {
class ParticleMgr;
}  // namespace gsys

namespace agl {

class RenderBuffer;
class DisplayList;
enum ShaderOptimizeType {};

namespace lyr {
class Renderer;
}

class DrawContext : public sead::DrawContext {
    SEAD_RTTI_OVERRIDE(DrawContext, sead::DrawContext)
    friend class ShaderProgram;
    friend class lyr::Renderer;
    friend class gsys::ParticleMgr;

public:
    DrawContext();
    ~DrawContext() override;

    void setCommandBuffer(DisplayList* buffer);
    void flushCommandBuffer();
    void setBoundRenderBuffer(const RenderBuffer* buffer);
    void barrierTexture(u32 flags);
    void barrierShader(u32 flags);
    bool isTextureDirty(u32 unused, s32 index) const;
    void setTextureDirty(s32 index);
    void changeShaderMode(ShaderMode mode, ShaderOptimizeType optimizeType);
    void setCommandBufferTemporary();

    /// The shader mode the context currently draws with.
    ShaderMode getShaderMode() const { return mShaderMode; }
    /// The shader optimization the context currently draws with.
    ShaderOptimizeType getShaderOptimizeType() const {
        return static_cast<ShaderOptimizeType>(mForceShaderModeChange);
    }

private:
    enum Flag : u8 {
        // The context records into the shared temporary command buffer and holds its lock.
        cFlagTemporaryCommandBuffer = 1 << 0,
    };

    DisplayList* mCommandBuffer;             // 0xf0
    const RenderBuffer* mBoundRenderBuffer;  // 0xf8
    sead::BitFlag<u8> mFlag;                 // 0x100
    ShaderMode mShaderMode;                  // 0x101
    u8 mForceShaderModeChange;               // 0x102
    u8 _103;                                 // 0x103
    u32 _104;                                // 0x104
    NVNcommandBuffer mNVNCommandBuffer;      // 0x108: NVN command buffer recorded into
    u64 mTextureDirty;                       // 0x1a8
};

KSYS_CHECK_SIZE_NX150(DrawContext, 0x1b0);

}  // namespace agl
