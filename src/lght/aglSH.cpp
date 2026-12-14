#include "lght/aglSH.h"

#include <cstring>

namespace agl::lght {

void SH::fillZero() {
    memset(this, 0, sizeof(SH));
}

}  // namespace agl::lght
