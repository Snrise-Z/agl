#include "postfx/aglBloom.h"

#include <prim/seadSafeString.h>

namespace agl::pfx {

Bloom::Context::~Context() {}

void Bloom::MRT::free(utl::DynamicTextureCache* cache) {
    for (s32 i = 0; i < 5; i++) {
        if (mTextureData[i] != nullptr) {
            cache->free(mTextureData[i]);
            mTextureData[i] = nullptr;
        }
    }
}

void Bloom::MRT::entry(DrawContext*, s32, const utl::DebugTexturePage&) const {
    for (s32 i = 0; i < 5; i++) {
        if (mTextureData[i] != nullptr)
            sead::FormatFixedSafeString<1024>("bloom:%d", i);
    }
}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the bloom effect in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::Bloom, agl::pfx::BloomParameter>;
