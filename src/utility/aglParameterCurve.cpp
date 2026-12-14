#include "utility/aglParameter.h"

namespace agl::utl {

// Instantiate the constructor in a translation unit that does not define ParameterBase, so the base
// constructor is called out of line instead of being inlined (as in the original binary).
template ParameterCurve<4>::ParameterCurve(const sead::SafeString& name,
                                           const sead::SafeString& label, IParameterObj* param_obj);

}  // namespace agl::utl
