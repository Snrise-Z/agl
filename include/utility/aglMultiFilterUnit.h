#pragma once

#include <basis/seadTypes.h>
#include <container/seadTList.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Utils/Types.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterList.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;

namespace hostio {
class Context;
class PropertyEvent;
}  // namespace hostio
}  // namespace sead

namespace agl {
class DrawContext;
}  // namespace agl

namespace agl::utl {

class MultiFilter;
class MultiFilterDrawContext;
class MultiFilterResultInfo;

// The Parameter<T> instantiations below are emitted by aglParameter.cpp; declaring them extern
// keeps this translation unit from emitting equally-named weak copies.
extern template class Parameter<bool>;
extern template class Parameter<s32>;
extern template class Parameter<f32>;
extern template class Parameter<sead::Vector2f>;

class MultiFilterUnit : public sead::TListNode<MultiFilterUnit*>,
                        public sead::hostio::Node,
                        public IParameterList {
    friend class MultiFilter;

public:
    enum class FilterType {
        cFilterType_Reduce = 0,
        cFilterType_Expand,
        cFilterType_Blur,
        cFilterType_ColorCorrection,
        cFilterType_ChangeFormat,
        cFilterType_ColorDrift,
        cFilterType_Trimming,
    };

    enum class FilterScale {
        cFilterScale_1 = 1,
        cFilterScale_2 = 2,
    };

    enum class BlurType {
        cBlurType_X = 1,
        cBlurType_Y = 2,
        cBlurType_XY = 3,
        cBlurType_All = 4,
    };

    MultiFilterUnit(FilterType type, int index);
    // The base teardown only resets the vtables; keeping it inline lets the filter units that
    // live in other translation units inline it into their own destructors.
    ~MultiFilterUnit() override {}

    static MultiFilterUnit* create(FilterType type, int index, sead::Heap* heap);
    static sead::SafeString getFilterName(FilterType type);

    void initialize(MultiFilter* filter, sead::TList<MultiFilterUnit*>* list, sead::Heap* heap);
    void destroy();
    void inactivate();
    void activate();

protected:
    virtual void doInitialize_(sead::Heap*) {}
    virtual void doDestroy_() {}
    virtual void doDraw_(agl::DrawContext* draw_context, MultiFilterDrawContext* context) const = 0;
    virtual void doCalcResultInfo_(MultiFilterResultInfo* result_info) const {}
    virtual void doResetParameters_() = 0;
    virtual void doGenMessage_(sead::hostio::Context* context) = 0;
    virtual void doListenPropertyEvent_(const sead::hostio::PropertyEvent* event) {}

    IParameterObj mParamObj;                                  // 0x70
    MultiFilter* mMultiFilter = nullptr;                      // 0xa0
    sead::TList<MultiFilterUnit*>* mpInactiveList = nullptr;  // 0xa8
    FilterType mFilterType;                                   // 0xb0
    u32 mFilterId;                                            // 0xb4, encoded from the type/index
    Parameter<bool> mEnable;                                  // 0xb8
    Parameter<bool> mActive;                                  // 0xd8
    Parameter<s32> mSaveIndex;                                // 0xf8
};

KSYS_CHECK_SIZE_NX150(MultiFilterUnit, 0x118);

}  // namespace agl::utl
