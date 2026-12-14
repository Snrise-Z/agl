#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <prim/seadSafeString.h>
#include "common/aglGPUCommon.hpp"
#include "common/aglTextureEnum.h"

namespace sead {
class Heap;
}  // namespace sead

namespace agl {
class DrawContext;
class TextureData;

namespace utl {

// Caches the dynamic textures a filter chain allocates, so that they can be reused between frames.
class DynamicTextureCache {
public:
    enum class AllocateType {};

    DynamicTextureCache();
    virtual ~DynamicTextureCache();

    void initialize(s32 max_texture_count, sead::Heap* heap);
    bool begin();
    void end();
    void pushBack_(TextureData* texture);

    TextureData* alloc(DrawContext*, const sead::SafeString& debug_label, TextureFormat, u32, u32,
                       u32, GPUMemVoidAddr*, AllocateType, bool);
    void free(TextureData* texture);

private:
    bool mIsDynamic;                             // 0x8
    sead::PtrArray<TextureData> mTexturesInUse;  // 0x10
    s32 mMaxTextureCount;                        // 0x20
    TextureData* mTextures;                      // 0x28
};

static_assert(sizeof(DynamicTextureCache) == 0x30);

}  // namespace utl
}  // namespace agl
