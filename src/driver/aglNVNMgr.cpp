#include "driver/aglNVNMgr.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/nin/seadGraphicsNvn.h>

#include "common/aglDrawContext.h"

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

}  // namespace agl::driver
