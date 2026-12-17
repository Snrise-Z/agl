#pragma once

#include <basis/seadTypes.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureEnum.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

/// Reads a texture back on the CPU by rendering it into a linear image buffer: beginPeek() sets
/// the buffer up and draws the texture into it, after which the pixels can be queried with peek().
class TextureDataImageAccessor {
public:
    TextureDataImageAccessor();
    virtual ~TextureDataImageAccessor();

    /// Releases the image buffer and its CPU-accessible memory.
    void finalizeImageBuffer();

    /// Creates an image buffer in the format the given texture is read back in, and points the
    /// render target at it.
    void initializeImageBuffer(const TextureData& texture_data, sead::Heap* heap);

    /// Uses the given texture's image memory directly instead of allocating an image buffer. The
    /// accessor then only borrows the memory and does not free it.
    void setLinearTexture(TextureData* texture_data);

    /// Draws the given texture into the image buffer so it can be read back.
    void updateImageBuffer(DrawContext* draw_context, const TextureData& texture_data) const;

    /// Prepares the image buffer for the given texture and reads it back: this sets the buffer up,
    /// draws the texture into it and waits for the GPU to finish.
    void beginPeek(DrawContext* draw_context, const TextureData& texture_data, sead::Heap* heap);

    /// Reads the pixel at the given coordinates, converting it to floating point components.
    void peek(sead::Vector4<f32>* out, s32 x, s32 y) const;

    /// Reads the pixel at the given coordinates as its raw integer components.
    void peek(sead::Vector4<u32>* out, s32 x, s32 y) const;

private:
    GPUMemAddrBase mImageAddr;                     // 0x008
    TextureFormat mTextureFormat;                  // 0x020, format the pixels are read back in
    u32 mImageRowPitch;                            // 0x024, bytes between two rows of the buffer
    mutable RenderBuffer mRenderBuffer;            // 0x028
    mutable TextureSampler mTextureSampler;        // 0x090
    mutable RenderTargetColor mRenderTargetColor;  // 0x200
    bool mIsLinearTexture;                         // 0x378, whether mImageAddr borrows its memory
};

KSYS_CHECK_SIZE_NX150(TextureDataImageAccessor, 0x380);

}  // namespace agl
