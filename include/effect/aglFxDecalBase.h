#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Graphics/aglFxDecalDrawer.h"

namespace agl {

class DrawContext;
class RenderTargetDepth;
class TextureSampler;

namespace fx {

/// The interface of a decal primitive that the decal drawers can draw.
class DecalBase {
public:
    virtual void draw(DrawContext* drawContext, s32 index, const RenderTargetDepth& depth,
                      const TextureSampler& sampler, DecalDrawer::cResolutionMode mode) const = 0;
    virtual ~DecalBase() {}

protected:
    DecalBase() = default;
};

}  // namespace fx
}  // namespace agl
