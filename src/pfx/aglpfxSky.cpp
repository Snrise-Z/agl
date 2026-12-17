#include "pfx/aglpfxSky.h"

namespace agl::pfx {

// NON_MATCHING: register allocation only; the member destructors are called on the same objects
// in the same order.
Sky::Context::~Context() {}

}  // namespace agl::pfx
