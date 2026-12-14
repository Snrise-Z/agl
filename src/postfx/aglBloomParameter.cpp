#include "postfx/aglBloomParameter.h"

namespace agl::utl {

// These instantiations already exist in aglParameter.cpp, where ParameterBase's accessors are
// visible and can be inlined into the generated virtual functions (clone in particular).
// Suppress duplicate instantiations here so that the linker does not pick this translation unit's
// version.
extern template class Parameter<bool>;
extern template class Parameter<f32>;
extern template class Parameter<s32>;
extern template class Parameter<sead::Color4f>;

}  // namespace agl::utl

namespace agl::pfx {

BloomParameter::BloomParameter() {}

}  // namespace agl::pfx
