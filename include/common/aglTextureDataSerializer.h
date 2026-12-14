#pragma once

#include "common/aglTextureDataSerializeInfo.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class TextureData;

class TextureDataSerializerTGA {
public:
    // The pixel depth of the serialized image.
    enum class TGAFormat {
        cTGAFormat_8bit = 0,
        cTGAFormat_24bit = 1,
        cTGAFormat_32bit = 2,
    };

    static bool serialize(DrawContext* draw_context, TextureDataSerializeInfo* info,
                          TGAFormat format, bool flip, const TextureData& texture, sead::Heap* heap,
                          sead::Heap* debug_heap);
    static bool serializeWithDebugHeap(DrawContext* draw_context, TextureDataSerializeInfo* info,
                                       TGAFormat format, bool flip, const TextureData& texture,
                                       sead::Heap* heap);

private:
    static bool writeTgaToBuffer(DrawContext* draw_context, TextureDataSerializeInfo* info,
                                 TGAFormat format, bool flip, const TextureData& texture,
                                 sead::Heap* heap, sead::Heap* debug_heap);
};

}  // namespace agl
