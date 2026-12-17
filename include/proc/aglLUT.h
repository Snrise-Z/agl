#pragma once

#include "KingSystem/Utils/Types.h"
#include "utility/aglParameter.h"

namespace sead::hostio {
class Context;
class Reflexible;
class PropertyEvent;
}  // namespace sead::hostio

namespace agl::proc {

/// A colour lookup table stored as four parameter curves. The curves can be kept in sync so that
/// only the first one is edited and the rest are copied from it.
class LUT {
public:
    LUT(const sead::SafeString& name, const sead::SafeString& label,
        agl::utl::IParameterObj* param_obj);
    ~LUT();

    void genMessageParameters(sead::hostio::Context* context);
    void listenPropertyEventParameters(sead::hostio::Reflexible* reflexible,
                                       const sead::hostio::PropertyEvent* event);

private:
    /// The curves the table is made of.
    agl::utl::ParameterCurve<4> mCurve;  // 0x000
    /// The number of curves the table is made of.
    s32 mCurveNum;  // 0x278
    /// True while the curves are edited as one and copied to all of them.
    bool mSyncCurves;  // 0x27c
};
KSYS_CHECK_SIZE_NX150(LUT, 0x280);

}  // namespace agl::proc
