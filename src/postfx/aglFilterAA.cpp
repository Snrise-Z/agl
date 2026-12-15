#include "postfx/aglFilterAA.h"

namespace agl::pfx {
FilterAA::Context::Context() {}

// NON_MATCHING: the same members are destroyed in the same order; only the compiler's scheduling
// of the address computations and its choice of scratch register for the GPUMemBlock vtable
// pointer differ.
FilterAA::Context::~Context() {}

}  // namespace agl::pfx
