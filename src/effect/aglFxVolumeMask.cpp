#include "effect/aglFxVolumeMask.h"

namespace agl::utl {

// The canonical instantiations live in aglParameter.cpp, where ParameterBase's accessors are
// visible and get inlined into the generated virtual functions (clone in particular). Suppress
// duplicate instantiations here so the linker does not pick this translation unit's version.
extern template class Parameter<bool>;
extern template class Parameter<f32>;
extern template class Parameter<s32>;
extern template class Parameter<sead::Color4f>;

}  // namespace agl::utl

namespace agl::fx {

// NON_MATCHING: the default color is materialized with immediate moves rather than being loaded
// from read-only constants; the same color is written.
VolumeMask::UnitParameter::UnitParameter() {
    mColor = sead::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
}

}  // namespace agl::fx
