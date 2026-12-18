#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglTextureData.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace env {

/// A cube map texture that can be rendered into, together with the render targets and the
/// irradiance textures the cube map renderer needs.
///
/// The real class lives in Nintendo's agl library; only the parts used by the decompiled cube
/// map manager code are modelled here.
class CubeMap {
public:
    CubeMap();
    ~CubeMap();

    void initialize(sead::Heap* heap, TextureFormat format, u32 width, u32 height);
    void initialize_();
    void initialize(GPUMemVoidAddr addr, u32 size, TextureFormat format, u32 width, u32 height);
    void initialize(sead::Heap* heap, TextureFormat format, u32 width, u32 height, u32 mip_num);
    void initialize(GPUMemVoidAddr addr, u32 size, TextureFormat format, u32 width, u32 height,
                    u32 mip_num);
    void initialize(const TextureData& texture_data);

    void begin(DrawContext*, bool, bool);
    void preDraw(DrawContext*, u32 array_slice, u32 mip_level);
    void preDraw(DrawContext*, u32 array_slice, u32 mip_level, u32 depth);
    void bindRenderBuffer(DrawContext*, const TextureData*, u32, u32, const TextureData*,
                          GPUMemVoidAddr, bool);
    void postDraw(DrawContext*, bool);
    void clear(DrawContext*, u32 target, const sead::Color4f& color);
    void end(DrawContext*);

    void renderToMipMapUnit(DrawContext*, const TextureSampler&, const TextureSampler&, u32, u32,
                            u32, u32, f32);
    void renderToMipMapImpl(DrawContext*, const TextureSampler&, u32, u32, u32, u32, f32, u32);
    void renderToMipMap(DrawContext*, const TextureSampler&, u32, u32, u32, f32);
    void renderToMipMap(DrawContext*, const TextureSampler&, u32, u32, u32, u32, u32, f32);
    void generateMipMapArray(DrawContext*, u32, u32, u32, u32, f32, bool);
    void renderIrradiance(DrawContext*, u32, u32, u32);

    /// The cube map texture itself; the sampler is the first member of the object.
    TextureSampler mTextureSampler;  // 0x000

private:
    /// Irradiance and scratch textures, the render buffer and the render targets. No decompiled
    /// code reads them through this header yet, so they are kept unnamed.
    u8 _170[0x550 - 0x170];  // 0x170

public:
    /// The render buffer the cube map faces are rendered into.
    RenderBuffer mRenderBuffer;  // 0x550

private:
    u8 _5b8[0x8b0 - 0x5b8];  // 0x5b8
};

KSYS_CHECK_SIZE_NX150(CubeMap, 0x8b0);

}  // namespace env
}  // namespace agl
