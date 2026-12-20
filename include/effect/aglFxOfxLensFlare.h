#pragma once

#include <basis/seadTypes.h>
#include <container/seadPtrArray.h>
#include <gfx/seadColor.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglFxOfxBase.h"
#include "KingSystem/Utils/Types.h"
#include "environment/aglEnvObj.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterObj.h"

namespace agl::fx {

/// The lens flare occluded effect: renders a ring of flare elements around the occlusion volume of
/// every view. Its own members are not decompiled yet.
class OfxLensFlare : public OfxBase {
public:
    // TODO
    class Preset : public OfxBase::PresetBase {
    public:
        class PresetElement {
        public:
            PresetElement(s32 index, agl::utl::IParameterObj* obj);

        private:
            agl::utl::Parameter<s32> mTextureIdx;                // 0x000
            agl::utl::Parameter<s32> mTexture2Idx;               // 0x020
            agl::utl::Parameter<f32> mPosition;                  // 0x040
            agl::utl::Parameter<f32> mRotate;                    // 0x060
            agl::utl::Parameter<f32> mIntensity;                 // 0x080
            agl::utl::Parameter<bool> mIsSizeZoom;               // 0x0a0
            agl::utl::Parameter<sead::Vector2f> mSize;           // 0x0c0
            agl::utl::Parameter<sead::Color4f> mColor;           // 0x0e0
            agl::utl::Parameter<s32> mBlendMode;                 // 0x108
            agl::utl::Parameter<bool> mIsEnableDraw;             // 0x128
            agl::utl::Parameter<bool> mIsEnableRotate;           // 0x148
            agl::utl::Parameter<bool> mIsEnableRotateInv;        // 0x168
            agl::utl::Parameter<bool> mIsEnableOccludedScaling;  // 0x188
            agl::utl::Parameter<bool> mIsEnableOccludedDec;      // 0x1a8
            agl::utl::Parameter<bool> mIsEnableOccludedAlpha;    // 0x1c8
            agl::utl::Parameter<bool> mIsEnableRotatePos;        // 0x1e8
            agl::utl::Parameter<f32> mRotatePosRate;             // 0x208
            agl::utl::Parameter<bool> mIsEnableEdgeScaling;      // 0x228
            agl::utl::Parameter<sead::Vector2f> mEdgeScaleRate;  // 0x248
            agl::utl::Parameter<f32> mCenterPosScalingRate;      // 0x268
            agl::utl::Parameter<f32> mCenterPosScalingPow;       // 0x288
            agl::utl::Parameter<f32> mCenterPosAlphaRate;        // 0x2a8
            agl::utl::Parameter<f32> mCenterPosAlphaPow;         // 0x2c8
            agl::utl::Parameter<bool> mIsEnableOctagon;          // 0x2e8
            agl::utl::Parameter<bool> mIsEnableAngleOcclusion;   // 0x308
            agl::utl::Parameter<f32> mAngleCenter;               // 0x328
            agl::utl::Parameter<f32> mAngleWidth;                // 0x348
            agl::utl::Parameter<f32> mAnglePower;                // 0x368
            s32 mIndex;                                          // 0x388
            s32 mState;                                          // 0x38c
        };

        /// The lens center position and billboard base axis of one view.
        class CenterPos {
        public:
            CenterPos(s32 index, agl::utl::IParameterObj* obj)
                : mCenterPos(sead::Vector2f::zero,
                             sead::FormatFixedSafeString<256>("CenterPos%d", index),
                             "視点毎のレンズ中心位置", obj),
                  mBaseAxis(0, sead::FormatFixedSafeString<256>("BaseAxis%d", index),
                            "ビルボード向きの基準軸", obj),
                  mIndex(index) {}

        private:
            agl::utl::Parameter<sead::Vector2f> mCenterPos;  // 0x00
            agl::utl::Parameter<s32> mBaseAxis;              // 0x20
            s32 mIndex;                                      // 0x40
        };
        KSYS_CHECK_SIZE_NX150(CenterPos, 0x48);

        Preset();
        ~Preset() override;

        SEAD_RTTI_OVERRIDE(OfxLensFlare::Preset, OfxBase::PresetBase)

        s32 getTypeID() const override;
        void initializeOfxImpl_(const OfxBase::PresetBase::CreateArg& arg,
                                sead::Heap* heap) override;
        virtual s32 getMaxElementNum() const;

        static const env::TypeInfo* sTypeInfo;

    private:
        sead::PtrArray<PresetElement> mElements;      // 0x2e8
        sead::PtrArray<CenterPos> mCenterPos;         // 0x2f8
        agl::utl::Parameter<f32> mSizeBaseScale;      // 0x308
        agl::utl::Parameter<s32> mCoreOcclusionType;  // 0x328
        agl::utl::Parameter<s32> mScrEdgeType;        // 0x348
        agl::utl::Parameter<f32> mScrEdgePow;         // 0x368
        agl::utl::Parameter<f32> mScrEdgeFlash;       // 0x388
    };
    KSYS_CHECK_SIZE_NX150(Preset, 0x3a8);

    // NOTE: OfxLensFlare derives from OfxBase, whose sead RTTI base declaration
    // (SEAD_RTTI_BASE(OfxBase), a sead::RuntimeTypeInfo::Root) is still missing from the game-tree
    // placeholder of OfxBase, so SEAD_RTTI_OVERRIDE(OfxLensFlare, OfxBase) would resolve its base
    // type info to env::EnvObj and build the wrong chain; it is declared here once the placeholder
    // declares SEAD_RTTI_BASE(OfxBase), as its sibling OfxBase::PresetBase already does.

    // TODO: not decompiled yet. The destructor destroys the effect's own members (the two arrays of
    // heap objects and the four vertex attributes of the flare ring) and, through the OfxBase base,
    // its element buffer (delete[] at this+0x118, count at 0x110), its OcclusionRenderer and the
    // EnvObj base; none of these are modelled yet.
    // The base constructor is out of line in the original, so derived classes must not inline it.
    OfxLensFlare();
    ~OfxLensFlare() override;

    s32 getTypeID() const override;
    f32 getOcclusionRate(s32 index) const override;
    void initializeImpl_(const OfxBase::CreateArg& arg, sead::Heap* heap) override;
    void updateImpl_() override;
    void calcContextImpl_(s32 index, const OfxBase::Context& context,
                          const OfxBase::UpdateViewGPUArg& arg) override;
    void updateGPUImpl_() override;
    void updateViewGPUImpl_(s32 index, const OfxBase::Context& context,
                            const OfxBase::UpdateViewGPUArg& arg) override;
    void drawImpl_(agl::DrawContext* context, s32 index, const agl::RenderBuffer& buffer,
                   const sead::Viewport& viewport, const OfxBase::Context& ctx,
                   const OcclusionRenderer& occlusion_renderer) const override;
    void drawDebugImpl_(agl::DrawContext* context, s32 index,
                        const OfxBase::Context& ctx) const override;
    void genMessageImpl_(sead::hostio::Context* context) override;
    void listenPropertyEventImpl_(const sead::hostio::PropertyEvent* event) override;
    // The maximum number of flare elements. This is a new virtual declared by OfxLensFlare itself
    // (the last slot of the original's vtable, which gsys::OfxLensFlareImpl overrides); OfxBase has
    // no getMaxElementNum. Nothing calls it virtually yet.
    virtual s32 getMaxElementNum() const;

    static const env::TypeInfo* sTypeInfo;

private:
    // The four flare-ring vertex attributes and the ring state that OfxLensFlare adds on top of
    // OfxBase are not decompiled yet; they fill the rest of the original instance.
    alignas(8) u8 mImplData[0x1518 - 0xcd0];  // 0xcd0
};
KSYS_CHECK_SIZE_NX150(OfxLensFlare, 0x1518);

static_assert(sizeof(OfxLensFlare::Preset::PresetElement) == 0x390,
              "agl::fx::OfxLensFlare::Preset::PresetElement size mismatch");

// TODO: the effect's own members (its preset bindings and instance data) are not modelled yet.
class OfxLensFlareDynamic : public OfxLensFlare {
public:
    /// The preset of the dynamic lens flare; it shares the ordinary lens flare's preset data.
    class Preset : public OfxLensFlare::Preset {
    public:
        ~Preset() override;

        SEAD_RTTI_OVERRIDE(OfxLensFlareDynamic::Preset, OfxLensFlare::Preset)

        s32 getTypeID() const override;

        static const env::TypeInfo* sTypeInfo;
    };

    /// Applies one lens flare placement to the preset this effect uses. The preset is reloaded from
    /// the parent preset whenever parent_index changes from the previous placement; the flare
    /// position and the preset's size base scale (the horizontal component of the placement's size)
    /// are then set. The intensity, colour and enable arguments are unused by the original.
    void setParam(s32 parent_index, f32 intensity, const sead::Vector3f& position,
                  const sead::Vector2f& size, const sead::Color4f& color, bool enable);

    SEAD_RTTI_OVERRIDE(OfxLensFlareDynamic, OfxLensFlare)

    static const env::TypeInfo* sTypeInfo;
};

}  // namespace agl::fx
