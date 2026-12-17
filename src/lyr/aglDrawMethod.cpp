#include "lyr/aglDrawMethod.h"

#include "lyr/aglRenderer.h"

namespace agl::lyr {

DrawMethod::~DrawMethod() {
    if (Renderer* renderer = Renderer::instance())
        renderer->removeDrawMethodByObject(this);
}

s32 DrawMethod::compare(const DrawMethod* a, const DrawMethod* b) {
    return a->mPriority - b->mPriority;
}

}  // namespace agl::lyr
