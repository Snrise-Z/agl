#pragma once

#include "environment/aglEnvObj.h"

namespace agl::pfx {

// TODO: this class has not been decompiled yet; only the vertex type is needed so far.
class DepthOfField {
public:
    /// One vertex of a full-screen depth-of-field pass.
    // TODO: the vertex layout has not been decompiled yet.
    struct Vertex;
};

// TODO
class DepthOfFieldObj : public env::EnvObj {
public:
    static const env::TypeInfo* sTypeInfo;
};

}  // namespace agl::pfx
