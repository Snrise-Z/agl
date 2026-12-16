#include "driver/aglNVNMgr.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/nin/seadGraphicsNvn.h>

#include "common/aglDrawContext.h"
#include "detail/aglPrivateResource.h"

namespace agl::driver {

// TODO: figure out whether these really are plain clear values.
static f32 cClearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
static volatile f32 cClearDepth[4] = {1.0f, 1.0f, 0.0f, 0.0f};

NVNMgr* NVNMgr::createInstance(sead::Heap* heap) {
    if (!sInstance) {
        u8* buffer = new (heap, alignof(NVNMgr)) u8[sizeof(NVNMgr)];
        SingletonDisposer_::sStaticDisposer =
            new (buffer + offsetof(NVNMgr, mSingletonDisposerBuf_)) SingletonDisposer_(heap);
        sInstance = new (buffer) NVNMgr;
    }
    return static_cast<NVNMgr*>(sInstance);
}

// NON_MATCHING: the three fields of the display list buffer's GPUMemAddr temporary are copied in
// reverse order; the copied values are identical.
NVNMgr::~NVNMgr() {
    if (mSamplerTable) {
        delete[] mSamplerTable;
        mSamplerTable = nullptr;
        mSamplerNum = 0;
    }
    mRegisteredSamplers.freeBuffer();
    if (mTextureTable) {
        delete[] mTextureTable;
        mTextureTable = nullptr;
        mTextureNum = 0;
    }
    GPUMemAddr<u8> buffer = mDisplayList.getBuffer();
    buffer.deleteGPUMemBlock();
}

void NVNMgr::debugCallback_(const sead::GraphicsNvn::NvnDebugCallbackParam& param) {}

bool NVNMgr::countupTexture(u32 texture_id) {
    s32 index = texture_id - mTextureIdBase;
    TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                   &mTextureTable[index] :
                                   mTextureTable;
    return entry->mRefCount++ != 0;
}

bool NVNMgr::releaseTexture(u32 texture_id) {
    s32 index = texture_id - mTextureIdBase;
    TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                   &mTextureTable[index] :
                                   mTextureTable;
    if (entry->mRefCount-- != 1)
        return false;

    mActiveTextureNum--;
    return true;
}

bool NVNMgr::isEqual(const NVNtexture& lhs, const NVNtexture& rhs) {
    return nvnTextureCompare(&lhs, &rhs);
}

bool NVNMgr::countupSampler(u32 sampler_id) {
    mCriticalSection2.lock();

    s32 index = sampler_id - mSamplerIdBase;
    SamplerTableEntry* entry = static_cast<u32>(mSamplerNum) > static_cast<u32>(index) ?
                                   &mSamplerTable[index] :
                                   mSamplerTable;
    entry->mRefCount++;

    mCriticalSection2.unlock();
    return true;
}

bool NVNMgr::releaseSampler(u32 sampler_id) {
    mCriticalSection2.lock();

    s32 index = sampler_id - mSamplerIdBase;
    SamplerTableEntry* entry = static_cast<u32>(mSamplerNum) > static_cast<u32>(index) ?
                                   &mSamplerTable[index] :
                                   mSamplerTable;

    bool released;
    if (--entry->mRefCount == 0) {
        mActiveSamplerNum--;
        released = true;
    } else {
        released = false;
    }

    mCriticalSection2.unlock();
    return released;
}

bool NVNMgr::isEqual(u32 sampler_id, const NVNsampler& sampler) const {
    s32 index = sampler_id - mSamplerIdBase;
    const SamplerTableEntry* entry = static_cast<u32>(mSamplerNum) > static_cast<u32>(index) ?
                                         &mSamplerTable[index] :
                                         mSamplerTable;
    return nvnSamplerCompare(&entry->mSampler, &sampler);
}

s32 NVNMgr::registerTexture_(s32 index, const NVNtexture* texture,
                             const NVNtextureView* texture_view, const char* name) {
    TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                   &mTextureTable[index] :
                                   mTextureTable;

    if (!entry->mRefCount.compareExchange(-1, 1))
        return -1;

    s32 texture_id = mTextureIdBase + index;

    sead::CriticalSection* critical_section = sead::GraphicsNvn::instance()->getCriticalSection2();
    critical_section->lock();
    nvnTexturePoolRegisterTexture(sead::GraphicsNvn::instance()->getTexturePool(), texture_id,
                                  texture, texture_view);
    critical_section->unlock();

    if (texture_view == nullptr) {
        if (nvnTextureGetFlags(texture) & (1 << 3))
            entry->mFlags |= 1;
        else
            entry->mFlags &= ~1u;
    }

    mActiveTextureNum++;
    return texture_id;
}

// NON_MATCHING: the original additionally performs a discarded load of the graphics layer's next
// texture id counter, for which there is no accessor; the loaded value is unused.
u32 NVNMgr::registerTexture(const NVNtexture* texture, const NVNtextureView* texture_view,
                            const char* name) {
    s32 index = mTextureHash++ & (mTextureNum - 1);
    s32 first = index;

    for (;;) {
        s32 other = (index + mTextureNum / 2) & (mTextureNum - 1);
        TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(other) ?
                                       &mTextureTable[other] :
                                       mTextureTable;
        entry->mRefCount.compareExchange(0, -1);

        s32 texture_id = registerTexture_(index, texture, texture_view, name);
        if (texture_id != -1)
            return texture_id;

        index = mTextureHash++ & (mTextureNum - 1);
        if (index == first)
            return 0;
    }
}

void NVNMgr::waitDrawDone(agl::DrawContext* draw_context) const {
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    sead::CriticalSection* critical_section = sead::GraphicsNvn::instance()->getCriticalSection1();

    critical_section->lock();

    NVNcommandHandle handle = nvnCommandBufferEndRecording(command_buffer);
    nvnQueueSubmitCommands(getNVNQueue(), 1, &handle);
    nvnQueueFinish(getNVNQueue());

    sead::GraphicsNvn::instance()->applyDeferredFinalizes();
    nvnCommandBufferBeginRecording(command_buffer);

    critical_section->unlock();
}

// NON_MATCHING: the flags atomic is lowered with a different scratch register for the address, and
// the version flag is tested with a byte load and the opposite branch layout; the values are
// identical.
void NVNMgr::clearCompressedFrameBufferColor(agl::DrawContext* draw_context,
                                             const agl::TextureData& texture) {
    s32 index = texture.mImageByteSize - mTextureIdBase;
    TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                   &mTextureTable[index] :
                                   mTextureTable;
    u32 flags = entry->mFlags.fetchAnd(~1u);

    if (!(mVersion & (1 << 19)) || !(flags & 1) || !(texture.mSurface.mAttribute & 2))
        return;

    s32 depth;
    if (texture.mSurface.mTextureType ==
        static_cast<u16>(TextureType::cTextureType_CubeMap_Array)) {
        // The six faces of a cube map are cleared as a six-slice 2D array.
        depth = 6;
    } else {
        s32 min_slice = texture.getMinSlice_();
        depth = min_slice > texture.mSurface.mDepth ? min_slice : texture.mSurface.mDepth;
    }

    NVNcopyRegion region;
    region.xoffset = 0;
    region.yoffset = 0;
    region.zoffset = 0;
    region.width = texture.mSurface.mWidth > 1 ? texture.mSurface.mWidth : 1;
    s32 min_height = texture.getMinHeight_();
    region.height = min_height > texture.mSurface.mHeight ? min_height : texture.mSurface.mHeight;
    region.depth = depth;

    nvnCommandBufferClearTexture(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                 reinterpret_cast<const NVNtexture*>(&texture.mTexture), nullptr,
                                 &region, cClearColor, 0xf);
}

// NON_MATCHING: the version flag is tested with a byte load and the branch that follows is laid out
// the other way round; the tested bit is identical.
void NVNMgr::clearCompressedFrameBufferDepth(agl::DrawContext* draw_context,
                                             const agl::TextureData& texture) {
    s32 index = texture.mImageByteSize - mTextureIdBase;
    TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                   &mTextureTable[index] :
                                   mTextureTable;
    u32 flags = entry->mFlags.fetchAnd(~1u);

    if (!(flags & 1) || !(mVersion & (1 << 20)))
        return;

    f32 depth = texture.mTextureFormat == static_cast<u16>(TextureFormat::cTextureFormat_Depth_16) ?
                    cClearDepth[0] :
                    cClearDepth[1];
    s32 width = texture.mSurface.mWidth > 1 ? texture.mSurface.mWidth : 1;
    s32 min_height = texture.getMinHeight_();
    s32 height = min_height > texture.mSurface.mHeight ? min_height : texture.mSurface.mHeight;

    draw_context->barrierTexture(7);

    nvnCommandBufferSetViewport(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer, 0, 0,
                                width, height);
    nvnCommandBufferSetScissor(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer, 0, 0,
                               width, height);
    nvnCommandBufferSetRenderTargets(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer, 0, nullptr, nullptr,
        reinterpret_cast<const NVNtexture*>(&texture.mTexture), nullptr);

    nvnCommandBufferClearDepthStencil(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                                      depth, static_cast<NVNboolean>(1), 0,
                                      texture.hasStencil() ? 0xff : 0);
}

NVNshaderStage NVNMgr::getNVNshaderStage(ShaderType type) {
    static const NVNshaderStage cStageTable[] = {
        NVN_SHADER_STAGE_VERTEX,
        NVN_SHADER_STAGE_FRAGMENT,
        NVN_SHADER_STAGE_GEOMETRY,
        NVN_SHADER_STAGE_COMPUTE,
    };
    return cStageTable[type];
}

// NON_MATCHING: the adaptive Z-cull flag is chosen with the opposite condition and the two
// candidate values in the other order, and the first depth-format subtraction is scheduled one
// instruction later; the chosen value is identical.
u32 NVNMgr::getTextureFlags(bool compressible, bool minimal_layout, NVNformat format) const {
    u32 flags = minimal_layout ? NVN_TEXTURE_FLAGS_MINIMAL_LAYOUT : 0;

    // Depth formats are always allocated as compressible; adaptive Z-culling is requested on top
    // of that when the driver supports it.
    if (static_cast<u32>(format) - static_cast<u32>(NVN_FORMAT_DEPTH16) < 5 || compressible) {
        flags |= NVN_TEXTURE_FLAGS_COMPRESSIBLE;
        if (static_cast<u32>(format) - static_cast<u32>(NVN_FORMAT_DEPTH16) < 5 &&
            (mVersion & (1 << 10)))
            flags |= NVN_TEXTURE_FLAGS_ADAPTIVE_ZCULL;
        return flags;
    }

    return flags;
}

// Converts a texture in linear layout to the tiled layout the GPU expects. The whole image is
// first copied to a scratch buffer whose alignment satisfies nvnTextureWriteTexels.
void NVNMgr::toTile(agl::TextureData* texture) {
    sead::Heap* heap = detail::PrivateResource::instance()->getWorkHeap();
    u8* dst = static_cast<u8*>(heap->tryAlloc(texture->mSurface.mStorageSize, 8));

    void* image_pool = texture->mImageAddr.mMemoryPool;
    u32 image_alignment = texture->mImageAddr.mAlignmentAddr;
    if (image_pool != nullptr)
        image_pool = nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(image_pool));
    memcpy(dst, static_cast<u8*>(image_pool) + image_alignment, texture->mSurface.mStorageSize);

    NVNcopyRegion region;
    region.zoffset = 0;
    region.xoffset = 0;
    region.yoffset = 0;
    region.width = texture->mSurface.mWidth > 1 ? texture->mSurface.mWidth : 1;
    s32 min_height = texture->getMinHeight_();
    region.height = min_height > texture->mSurface.mHeight ? min_height : texture->mSurface.mHeight;

    switch (texture->mSurface.mTextureType) {
    case static_cast<u16>(TextureType::cTextureType_3D):
    case static_cast<u16>(TextureType::cTextureType_1D_Array): {
        s32 min_slice = texture->getMinSlice_();
        region.depth = min_slice > texture->mSurface.mDepth ? min_slice : texture->mSurface.mDepth;
        break;
    }
    case static_cast<u16>(TextureType::cTextureType_CubeMap_Array):
        region.depth = 6;
        break;
    default:
        region.depth = 1;
        break;
    }

    nvnTextureWriteTexels(reinterpret_cast<const NVNtexture*>(&texture->mTexture), nullptr, &region,
                          dst);
    nvnTextureFlushTexels(reinterpret_cast<const NVNtexture*>(&texture->mTexture), nullptr,
                          &region);

    heap->free(dst);
}

// Copies a texture from the tiled GPU layout back to a linear buffer synchronously, using a
// temporary buffer object and draw context to record the copy.
void NVNMgr::toLinearSync(GPUMemVoidAddr addr, const agl::TextureData& texture) {
    // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
    GPUMemAddrBase& mem_addr = reinterpret_cast<GPUMemAddrBase&>(addr);
    mem_addr.flushCPUCache(texture.mSurface.mStorageSize);

    NVNbufferBuilder builder;
    nvnBufferBuilderSetDevice(&builder, getNVNDevice());
    nvnBufferBuilderSetDefaults(&builder);
    nvnBufferBuilderSetStorage(&builder, reinterpret_cast<NVNmemoryPool*>(addr.mMemoryPool),
                               static_cast<ptrdiff_t>(static_cast<u32>(addr.mAlignmentAddr)),
                               texture.mSurface.mStorageSize);

    NVNbuffer buffer;
    nvnBufferInitialize(&buffer, &builder);

    NVNcopyRegion region;
    region.zoffset = 0;
    region.xoffset = 0;
    region.yoffset = 0;
    region.width = texture.mSurface.mWidth > 1 ? texture.mSurface.mWidth : 1;
    s32 min_height = texture.getMinHeight_();
    region.height = min_height > texture.mSurface.mHeight ? min_height : texture.mSurface.mHeight;
    region.depth = 1;

    agl::DrawContext draw_context;
    draw_context.setCommandBufferTemporary();

    NVNcommandBuffer* command_buffer = draw_context.getCommandBuffer()->ToData()->pNvnCommandBuffer;
    const NVNtexture* nvn_texture = reinterpret_cast<const NVNtexture*>(&texture.mTexture);
    NVNbufferAddress buffer_address = nvnBufferGetAddress(&buffer);
    nvnCommandBufferCopyTextureToBuffer(command_buffer, nvn_texture, nullptr, &region,
                                        buffer_address, 0);

    waitDrawDone(&draw_context);
    draw_context.flushCommandBuffer();

    nvnBufferFinalize(&buffer);
    mem_addr.invalidateCPUCache(texture.mSurface.mStorageSize);
}

// NON_MATCHING: the pool type word and the version word are loaded into registers in the opposite
// order; the computed value is identical.
void NVNMgr::setMemoryPoolSettingTexture(sead::BitFlag<u32>* flags) const {
    flags->setDirect((flags->getDirect() & ~u32(7)) | (mVersion & 2 ? 4 : 1));
}

void NVNMgr::enableTiledCaching(agl::DrawContext* draw_context, u32 tile_width,
                                u32 tile_height) const {
    if (mVersion & 0x30000)
        return;

    if (mVersion & 0x40000) {
        tile_width = mTileWidth;
        tile_height = mTileHeight;
    }

    nvnCommandBufferSetTiledCacheAction(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        NVN_TILED_CACHE_ACTION_ENABLE);
    nvnCommandBufferSetTiledCacheTileSize(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer, tile_width, tile_height);
}

void NVNMgr::disableTiledCaching(agl::DrawContext* draw_context) const {
    if (mVersion & 0x30000)
        return;

    nvnCommandBufferSetTiledCacheAction(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        NVN_TILED_CACHE_ACTION_DISABLE);
}

void NVNMgr::beginTiledCachingDebug(agl::DrawContext* draw_context) const {
    if (!(mVersion & 0x10000))
        return;

    nvnCommandBufferSetTiledCacheAction(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        NVN_TILED_CACHE_ACTION_ENABLE);
    nvnCommandBufferSetTiledCacheTileSize(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer, mTileWidth, mTileHeight);
}

void NVNMgr::endTiledCachingDebug(agl::DrawContext* draw_context) const {
    if (!(mVersion & 0x10000))
        return;

    nvnCommandBufferSetTiledCacheAction(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        NVN_TILED_CACHE_ACTION_DISABLE);
}

void NVNMgr::nvnMemoryPoolInitialize(NVNmemoryPool* pool, const NVNmemoryPoolBuilder* builder) {
    ::nvnMemoryPoolInitialize(pool, builder);
}

void NVNMgr::nvnCommandBufferBindTexture(agl::DrawContext* draw_context, u64 texture,
                                         const agl::ShaderLocation& location, s32 index) {
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;

    u32 dirty_flags = 0;
    s8 vertex_location = location.getLocation(cShaderType_Vertex);
    if (vertex_location != -1) {
        ::nvnCommandBufferBindTexture(command_buffer, getNVNshaderStage(cShaderType_Vertex),
                                      vertex_location, texture);
        dirty_flags |= 1;
    }
    s8 fragment_location = location.getLocation(cShaderType_Fragment);
    if (fragment_location != -1) {
        ::nvnCommandBufferBindTexture(command_buffer, getNVNshaderStage(cShaderType_Fragment),
                                      fragment_location, texture);
        dirty_flags |= 2;
    }
    s8 geometry_location = location.getLocation(cShaderType_Geometry);
    if (geometry_location != -1) {
        ::nvnCommandBufferBindTexture(command_buffer, getNVNshaderStage(cShaderType_Geometry),
                                      geometry_location, texture);
        dirty_flags |= 4;
    }
    s8 compute_location = location.getLocation(cShaderType_Compute);
    if (compute_location != -1) {
        ::nvnCommandBufferBindTexture(command_buffer, getNVNshaderStage(cShaderType_Compute),
                                      compute_location, texture);
        dirty_flags |= 8;
    }

    if (dirty_flags == 0)
        return;
    if (mVersion & (1 << 25))
        return;

    if (draw_context->isTextureDirty(dirty_flags, index))
        draw_context->barrierTexture(2);
}

void NVNMgr::nvnCommandBufferBindImage(agl::DrawContext* draw_context, u64 image,
                                       const agl::ShaderLocation& location, s32 index) {
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;

    u32 dirty_flags = 0;
    s8 vertex_location = location.getLocation(cShaderType_Vertex);
    if (vertex_location != -1) {
        ::nvnCommandBufferBindImage(command_buffer, getNVNshaderStage(cShaderType_Vertex),
                                    vertex_location, image);
        dirty_flags |= 1;
    }
    s8 fragment_location = location.getLocation(cShaderType_Fragment);
    if (fragment_location != -1) {
        ::nvnCommandBufferBindImage(command_buffer, getNVNshaderStage(cShaderType_Fragment),
                                    fragment_location, image);
        dirty_flags |= 2;
    }
    s8 geometry_location = location.getLocation(cShaderType_Geometry);
    if (geometry_location != -1) {
        ::nvnCommandBufferBindImage(command_buffer, getNVNshaderStage(cShaderType_Geometry),
                                    geometry_location, image);
        dirty_flags |= 4;
    }
    s8 compute_location = location.getLocation(cShaderType_Compute);
    if (compute_location != -1) {
        ::nvnCommandBufferBindImage(command_buffer, getNVNshaderStage(cShaderType_Compute),
                                    compute_location, image);
        dirty_flags |= 8;
    }

    if (dirty_flags == 0)
        return;
    if (mVersion & (1 << 25))
        return;

    if (draw_context->isTextureDirty(dirty_flags, index))
        draw_context->barrierTexture(6);
}

void NVNMgr::invalidateGPUCacheColor(agl::DrawContext* draw_context, s32 texture_index) const {
    if (texture_index == -1)
        return;

    if (mVersion & (1 << 21)) {
        s32 index = texture_index - mTextureIdBase;
        TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                       &mTextureTable[index] :
                                       mTextureTable;
        if (!(entry->mFlags & 2)) {
            draw_context->setTextureDirty(texture_index);
            return;
        }
    }

    if (!(mVersion & (1 << 24))) {
        draw_context->barrierTexture(2);
        return;
    }

    draw_context->barrierTexture(1);
}

void NVNMgr::invalidateGPUCacheDepth(agl::DrawContext* draw_context, s32 texture_index) const {
    if (texture_index == -1)
        return;

    if (mVersion & (1 << 21)) {
        s32 index = texture_index - mTextureIdBase;
        TextureTableEntry* entry = static_cast<u32>(mTextureNum) > static_cast<u32>(index) ?
                                       &mTextureTable[index] :
                                       mTextureTable;
        if (!(entry->mFlags & 2)) {
            draw_context->setTextureDirty(texture_index);
            return;
        }
    }

    if (!(mVersion & (1 << 24))) {
        draw_context->barrierTexture(2);
        return;
    }

    draw_context->barrierTexture(1);
}

void NVNMgr::nvnCommandBufferBarrier(agl::DrawContext* draw_context, Barrier barrier) {
    switch (barrier) {
    case Barrier_Texture:
        draw_context->barrierTexture(4);
        break;
    case Barrier_Shader:
        draw_context->barrierShader(8);
        break;
    }
}

void NVNMgr::nvnCommandBufferBarrier_Shader(agl::DrawContext* draw_context, bool enable) {
    if (!enable)
        return;

    ::nvnCommandBufferBarrier(draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
                              NVN_BARRIER_ORDER_INDIRECT_DATA_BIT |
                                  NVN_BARRIER_INVALIDATE_SHADER_BIT);
}

}  // namespace agl::driver
