#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <prim/seadBitFlag.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace env {

/// A cube map the environment reflection renderer draws into. The cube map image is either owned
/// by the object (allocated on a heap) or supplied as an external GPU address. Rendering a face
/// happens in two steps: begin() allocates the colour and depth render targets, preDraw() binds a
/// single face of the cube map, and postDraw() copies the rendered face texture into the cube map
/// image. end() releases the render targets.
class CubeMap {
public:
    CubeMap();
    ~CubeMap();

    /// Allocates the cube map image on the heap. It is a single cube map (six slices).
    void initialize(sead::Heap* heap, TextureFormat format, u32 size, u32 mip_level_num);
    /// Uses a caller supplied GPU address for the cube map image. It is a single cube map.
    void initialize(GPUMemVoidAddr addr, u32 offset, TextureFormat format, u32 size,
                    u32 mip_level_num);
    /// Allocates an image of cube_map_num cube maps on the heap.
    void initialize(sead::Heap* heap, TextureFormat format, u32 size, u32 cube_map_num,
                    u32 mip_level_num);
    /// Uses a caller supplied GPU address for an image of cube_map_num cube maps.
    void initialize(GPUMemVoidAddr addr, u32 offset, TextureFormat format, u32 size,
                    u32 cube_map_num, u32 mip_level_num);
    /// Takes over the image and sampler state of an already initialized texture.
    void initialize(const TextureData& texture_data);

    /// Allocates the render targets used to draw one face. Returns whether they are ready.
    bool begin(DrawContext* draw_context, bool render_color, bool render_depth);
    /// Binds the cube map face of the given cube map and mip level so the scene can be drawn into
    /// it. Returns false when begin() has not been called.
    bool preDraw(DrawContext* draw_context, u32 cube_map_index, u32 face, u32 mip_level);
    /// Binds the face of the first cube map. Returns false when begin() has not been called.
    bool preDraw(DrawContext* draw_context, u32 face, u32 mip_level);
    /// Copies the rendered face texture into the cube map image and releases the face state.
    void postDraw(DrawContext* draw_context, bool flip);
    /// Clears every face of every mip level of the cube map starting at cube_map_index.
    void clear(DrawContext* draw_context, u32 cube_map_index, const sead::Color4f& color);
    /// Releases the render targets allocated by begin().
    void end(DrawContext* draw_context);

    void renderToMipMapUnit(DrawContext*, const TextureSampler&, const TextureSampler&, u32, u32,
                            u32, u32, f32);
    void renderToMipMapImpl(DrawContext*, const TextureSampler&, u32, u32, u32, u32, f32, u32);
    void renderToMipMap(DrawContext*, const TextureSampler&, u32, u32, u32, f32);
    void renderToMipMap(DrawContext*, const TextureSampler&, u32, u32, u32, u32, u32, f32);
    void generateMipMapArray(DrawContext*, u32, u32, u32, u32, f32, bool);
    void renderIrradiance(DrawContext*, u32, u32, u32);

private:
    enum Flag : u8 {
        cFlagInitialized = 1 << 0,     // the sampler has been given the texture data
        cFlagOwnsGPUMem = 1 << 1,      // the image GPU memory was allocated on a heap
        cFlagExternalGPUMem = 1 << 2,  // the image GPU memory belongs to the caller
        cFlagBegan = 1 << 3,           // begin() allocated the render targets
        cFlagPreDrew = 1 << 4,         // preDraw() bound a render target already
        cFlagPrepared = 1 << 5,        // begin() succeeded so preDraw()/postDraw() may run
        cFlagRenderColor = 1 << 6,     // a colour render target was allocated
        cFlagCubeMapArray = 1 << 7,    // the image holds more than one cube map
    };

    void initialize_();
    void bindRenderBuffer(DrawContext* draw_context, const TextureData* color_texture,
                          u32 mip_level, u32 array_slice, const TextureData* depth_texture,
                          GPUMemVoidAddr hi_z_addr, bool invalidate_gpu_cache);

    /// Releases the image GPU memory owned by the object and resets the ownership flags.
    void releaseGPUMem_() {
        if (mFlags.isOn(cFlagInitialized)) {
            if (mFlags.isOn(cFlagOwnsGPUMem)) {
                if (mImageAddr.isValid())
                    mImageAddr.deleteGPUMemBlock();
                if (mMipAddr.isValid())
                    mMipAddr.deleteGPUMemBlock();
            }

            mImageAddr.invalidate();
            mMipAddr.invalidate();
            mFlags.reset(cFlagInitialized | cFlagOwnsGPUMem | cFlagExternalGPUMem |
                         cFlagCubeMapArray);
        }
    }

public:
    /// The sampler the environment reflection renderer reads the cube map with.
    TextureSampler mTextureSampler;  // 0x000

private:
    TextureData mTextureData;               // 0x170
    GPUMemAddrBase mImageAddr;              // 0x298
    GPUMemAddrBase mMipAddr;                // 0x2b0
    TextureData* mpColorTexture = nullptr;  // 0x2c8, allocated by the dynamic texture allocator
    TextureData mColorTextureData;          // 0x2d0
    TextureData* mpDepthTexture = nullptr;  // 0x3f8, allocated by the dynamic texture allocator
    GPUMemAddrBase mDepthAddr;              // 0x400
    TextureData mDepthTextureData;          // 0x418
    u32 mCubeMapIndex;                      // 0x540, the cube map preDraw() is drawing
    u32 mFace;                              // 0x544, the face preDraw() is drawing
    u32 mMipLevel;                          // 0x548, the mip level preDraw() is drawing
    u32 mPreDrawSize;                       // 0x54c, the face size preDraw() prepared

public:
    /// The render buffer the cube map faces are rendered into.
    RenderBuffer mRenderBuffer;  // 0x550

private:
    RenderTargetColor mRenderTargetColor;  // 0x5b8
    RenderTargetDepth mRenderTargetDepth;  // 0x730
    sead::BitFlag<u8> mFlags;              // 0x8a8
};

KSYS_CHECK_SIZE_NX150(CubeMap, 0x8b0);

}  // namespace env
}  // namespace agl
