#pragma once

#include <nn/gfx/gfx_Types.h>
#include "KingSystem/Graphics/aglVertexBuffer.h"

namespace agl {

/// Initializes a gfx buffer that wraps the GPU memory block used by the vertex buffer.
void initGfxBufferFromVertexBuffer(nn::gfx::Buffer* buffer, const VertexBuffer& vertex_buffer);

}  // namespace agl
