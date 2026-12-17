#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadDrawContext.h>
#include <prim/seadRuntimeTypeInfo.h>
#include <thread/seadCriticalSection.h>

#include "common/aglShaderEnum.h"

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

private:
    DisplayList* mCommandBuffer;             // 0xf0
    const RenderBuffer* mBoundRenderBuffer;  // 0xf8
    u8 _100;                                 // 0x100
    ShaderMode mShaderMode;                  // 0x101
    u8 mForceShaderModeChange;               // 0x102
    u8 _103;                                 // 0x103
    u32 _104;                                // 0x104
    u32 _10c;                                // 0x10c
    void* gap2[19];                          // 0x110
    long mTextureDirty;                      // 0x1a8
};

}  // namespace agl
