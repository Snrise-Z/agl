#pragma once

#include "effect/aglFxDecalSimple.h"

namespace agl::fx {

/// The decal AO objects are drawn as simple planar decals into the alpha channel of the decal
/// buffer only.
class DecalAo : public DecalSimple {
public:
    DecalAo();
    ~DecalAo() override;
};

}  // namespace agl::fx
