#include "common/aglRenderBuffer.h"

namespace agl {

// The GL driver flips the Y axis by drawing a quad; on NVN the flip is applied when the render
// buffer is bound, so this is a no-op.
void RenderBuffer::drawFlipYGL_(DrawContext*, bool, bool) const {}

}  // namespace agl
