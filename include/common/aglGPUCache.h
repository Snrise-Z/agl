#pragma once

namespace agl {

class DrawContext;

/// Invalidates the GPU caches that back textures and shaders.
class GPUCache {
public:
    static void invalidateAll(DrawContext* drawContext);
};

}  // namespace agl
