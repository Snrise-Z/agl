#include "effect/aglFxOfxLensFlare.h"

#include <basis/seadNew.h>

namespace agl::fx {

OfxLensFlare::Preset::PresetElement::PresetElement(s32 index, agl::utl::IParameterObj* obj)
    : mTextureIdx(-1, sead::FormatFixedSafeString<256>("TextureIdx%d", index), "テクスチャ番号",
                  obj),
      mTexture2Idx(-1, sead::FormatFixedSafeString<256>("Texture2Idx%d", index), "テクスチャ番号2",
                   obj),
      mPosition(0.0f, sead::FormatFixedSafeString<256>("Position%d", index), "位置", obj),
      mRotate(0.0f, sead::FormatFixedSafeString<256>("Rotate%d", index), "角度", obj),
      mIntensity(1.0f, sead::FormatFixedSafeString<256>("Intensity%d", index), "強度", obj),
      mIsSizeZoom(false, sead::FormatFixedSafeString<256>("IsSizeZoom%d", index), "サイズを拡縮",
                  obj),
      mSize(sead::Vector2f(0.1f, 0.1f), sead::FormatFixedSafeString<256>("Size%d", index), "サイズ",
            obj),
      mColor(sead::Color4f::cWhite, sead::FormatFixedSafeString<256>("Color%d", index), "色", obj),
      mBlendMode(0, sead::FormatFixedSafeString<256>("BlendMode%d", index), "合成モード", obj),
      mIsEnableDraw(false, sead::FormatFixedSafeString<256>("IsEnableDraw%d", index), "有効", obj),
      mIsEnableRotate(false, sead::FormatFixedSafeString<256>("IsEnableRotate%d", index),
                      "ライト方向に回転", obj),
      mIsEnableRotateInv(false, sead::FormatFixedSafeString<256>("IsEnableRotateInv%d", index),
                         "ライトと逆方向に回転", obj),
      mIsEnableOccludedScaling(false,
                               sead::FormatFixedSafeString<256>("IsEnableOccludedScaling%d", index),
                               "遮蔽率でスケール", obj),
      mIsEnableOccludedDec(true, sead::FormatFixedSafeString<256>("IsEnableOccludedDec%d", index),
                           "遮蔽率でテクスチャカラーを減算", obj),
      mIsEnableOccludedAlpha(true,
                             sead::FormatFixedSafeString<256>("IsEnableOccludedAlpha%d", index),
                             "遮蔽率で透明にする", obj),
      mIsEnableRotatePos(false, sead::FormatFixedSafeString<256>("IsEnableRotatePos%d", index),
                         "位置依存回転", obj),
      mRotatePosRate(1.0f, sead::FormatFixedSafeString<256>("RotatePosRate%d", index),
                     "位置依存回転の勢い", obj),
      mIsEnableEdgeScaling(false, sead::FormatFixedSafeString<256>("IsEnableEdgeScaling%d", index),
                           "フレームアウトでスケーリングする", obj),
      mEdgeScaleRate(sead::Vector2f(1.0f, 1.0f),
                     sead::FormatFixedSafeString<256>("EdgeScaleRate%d", index),
                     "フレームアウトスケーリングの度合い", obj),
      mCenterPosScalingRate(0.0f, sead::FormatFixedSafeString<256>("CenterPosScalingRate%d", index),
                            "中心からの距離でスケーリングする度合い", obj),
      mCenterPosScalingPow(2.0f, sead::FormatFixedSafeString<256>("CenterPosScalingPow%d", index),
                           "中心からの距離でスケーリングする按配", obj),
      mCenterPosAlphaRate(0.0f, sead::FormatFixedSafeString<256>("CenterPosAlphaRate%d", index),
                          "中心からの距離でAlphaする度合い", obj),
      mCenterPosAlphaPow(2.0f, sead::FormatFixedSafeString<256>("CenterPosAlphaPow%d", index),
                         "中心からの距離でAlphaする按配", obj),
      mIsEnableOctagon(false, sead::FormatFixedSafeString<256>("IsEnableOctagon%d", index),
                       "八角形ポリゴンを使う", obj),
      mIsEnableAngleOcclusion(false,
                              sead::FormatFixedSafeString<256>("IsEnableAngleOcclusion%d", index),
                              "角度遮蔽", obj),
      mAngleCenter(0.0f, sead::FormatFixedSafeString<256>("AngleCenter%d", index), "中心角度", obj),
      mAngleWidth(0.5f, sead::FormatFixedSafeString<256>("AngleWidth%d", index), "開き角度", obj),
      mAnglePower(1.0f, sead::FormatFixedSafeString<256>("AnglePower%d", index), "角度遮蔽のカーブ",
                  obj),
      mIndex(index), mState(0) {}

OfxLensFlare::Preset::Preset()
    : mSizeBaseScale(100.0f, "SizeBaseScale", "サイズを奥行で拡縮する場合の基準スケール", this),
      mCoreOcclusionType(0, "CoreOcclusionType", "コア遮蔽率の扱い", this),
      mScrEdgeType(0, "ScrEdgeType", "画面端の扱い", this),
      mScrEdgePow(1.0f, "ScrEdgePow", "画面端率の具合", this),
      mScrEdgeFlash(10.0f, "ScrEdgeFlash", "画面端でフラッシュする強さ", this) {}

OfxLensFlare::Preset::~Preset() {
    for (s32 i = 0; i < mCenterPos.size(); ++i)
        delete mCenterPos[i];
    mCenterPos.freeBuffer();

    for (s32 i = 0; i < mElements.size(); ++i)
        delete mElements[i];
    mElements.freeBuffer();
}

void OfxLensFlare::Preset::initializeOfxImpl_(const OfxBase::PresetBase::CreateArg& arg,
                                              sead::Heap* heap) {
    s32 element_num = getMaxElementNum();
    mElements.allocBuffer(element_num, heap, sizeof(void*));
    for (s32 i = 0; i < element_num; ++i) {
        PresetElement* element = new (heap) PresetElement(i, this);
        mElements.pushBack(element);
    }

    mCenterPos.allocBuffer(arg.mNumViews, heap, sizeof(void*));
    for (s32 i = 0; i < arg.mNumViews; ++i) {
        CenterPos* center_pos = new (heap) CenterPos(i, this);
        mCenterPos.pushBack(center_pos);
    }
}

s32 OfxLensFlare::Preset::getTypeID() const {
    return sTypeInfo->id;
}

s32 OfxLensFlare::Preset::getMaxElementNum() const {
    return 20;
}

const env::TypeInfo* OfxLensFlare::Preset::sTypeInfo = nullptr;

s32 OfxLensFlare::getTypeID() const {
    return sTypeInfo->id;
}

s32 OfxLensFlare::getMaxElementNum() const {
    return 20;
}

const env::TypeInfo* OfxLensFlare::sTypeInfo = nullptr;

OfxLensFlareDynamic::Preset::~Preset() = default;

s32 OfxLensFlareDynamic::Preset::getTypeID() const {
    return sTypeInfo->id;
}

const env::TypeInfo* OfxLensFlareDynamic::Preset::sTypeInfo = nullptr;
const env::TypeInfo* OfxLensFlareDynamic::sTypeInfo = nullptr;

}  // namespace agl::fx

template agl::env::EnvObj*
agl::env::EnvObj::TypeToID<agl::fx::OfxLensFlare::Preset>::createInstance(sead::Heap*);
