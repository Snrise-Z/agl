#include "postfx/aglDepthOfField.h"

namespace agl::pfx {

DepthOfField::TempVignetting::TempVignetting(DepthOfField* owner, s32 index,
                                             const sead::SafeString& name)
    : mType(0, "type", "形状", this), mRange(sead::Vector2f(0.25f, 1.0f), "range", "変化幅", this),
      mScale(sead::Vector2f(1.0f, 1.0f), "scale", "スケール", this),
      mTrans(sead::Vector2f(0.0f, 0.0f), "trans", "オフセット", this), mOwner(owner),
      mIndex(index) {
    owner->mParameterIO.addObj(this, name);
}

bool DepthOfField::TempVignetting::preWrite_() const {
    return false;
}

void DepthOfField::TempVignetting::postRead_() {
    DepthOfField* const depth_of_field = mOwner;
    const s32 index = mIndex;
    const s32 type = mType.ref();

    if (index == 0) {
        depth_of_field->mContextParameters[0]->mVignettingShape0.mType = type;
        depth_of_field->mContextParameters[0]->mVignettingShape0.mScale = mScale.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape0.mTrans = mTrans.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape0.mRange = mRange.ref();
    } else {
        depth_of_field->mContextParameters[0]->mVignettingShape1.mType = type;
        depth_of_field->mContextParameters[0]->mVignettingShape1.mScale = mScale.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape1.mTrans = mTrans.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape1.mRange = mRange.ref();
    }

    depth_of_field->assignShaderProgram_();
}

void DepthOfFieldParameter::VignettingShapeParam::initialize(const sead::SafeString& name,
                                                             utl::IParameterObj* param_obj,
                                                             sead::Heap*) {
    mType.init(0, sead::FormatFixedSafeString<32>("%s_type", name.cstr()), "形状", param_obj);
    mRange.init(sead::Vector2f(0.25f, 1.0f),
                sead::FormatFixedSafeString<32>("%s_range", name.cstr()), "変化幅", param_obj);
    mScale.init(sead::Vector2f(1.0f, 1.0f),
                sead::FormatFixedSafeString<32>("%s_scale", name.cstr()), "スケール", param_obj);
    mTrans.init(sead::Vector2f(0.0f, 0.0f),
                sead::FormatFixedSafeString<32>("%s_trans", name.cstr()), "オフセット", param_obj);
}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the depth of field effect in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::DepthOfField,
                                                agl::pfx::DepthOfFieldParameter>;
