#include "utility/aglParameter.h"

#include "proc/aglLUT.h"

namespace agl::utl {

// Instantiate the constructor in a translation unit that does not define ParameterBase, so the base
// constructor is called out of line instead of being inlined (as in the original binary).
template ParameterCurve<4>::ParameterCurve(const sead::SafeString& name,
                                           const sead::SafeString& label, IParameterObj* param_obj);

}  // namespace agl::utl

namespace agl::proc {

LUT::LUT(const sead::SafeString& name, const sead::SafeString& label,
         agl::utl::IParameterObj* param_obj)
    : mCurve(name, label, param_obj), mCurveNum(4), mSyncCurves(false) {}

LUT::~LUT() {}

}  // namespace agl::proc
