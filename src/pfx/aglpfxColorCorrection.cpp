#include "pfx/aglpfxColorCorrection.h"

#include "KingSystem/Graphics/aglDebugTexturePage.h"

namespace agl::pfx {

ColorCorrection::~ColorCorrection() {
    destroy_();
}

void ColorCorrection::destroy_() {
    if (mTextureSamplers != nullptr) {
        delete[] mTextureSamplers;
        mTextureSamplers = nullptr;
        mTextureSamplerNum = 0;
    }

    mTextureDataMemAddr.deleteGPUMemBlock();

    if (mDebugTexturePage != nullptr) {
        mDebugTexturePage->cleanUp();
        delete mDebugTexturePage;
        mDebugTexturePage = nullptr;
    }
}

// NON_MATCHING: only the loop back-edge differs: the compiler tests the curve object's offset
// instead of the curve data's offset, which count down to zero on the same iteration.
void ColorCorrection::resetAll() {
    mHue = 0.0f;
    mSaturation = 1.0f;
    mBrightness = 1.0f;
    mGamma = 1.0f;

    mLUT.mCurve.reset();

    mOrderToycamHsb = false;

    for (s32 i = 0; i < 8; ++i) {
        const f32 value = static_cast<f32>(i) / 7.0f;
        mCurvePoint[i] = sead::Color4f(value, value, value, value);
    }
    mCurvePoint[8] = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);

    mToycamOffset1 = sead::Color4f::cBlack;
    mToycamOffset2 = sead::Color4f::cBlack;
    mToycamLevel1 = sead::Color4f::cWhite;
    mToycamLevel2 = sead::Color4f::cWhite;
    mToycamSaturation1 = 1.0f;
    mToycamSaturation2 = 1.0f;
    mToycamBrightness = 1.0f;
    mToycamContrast = 1.0f;
    mToycamMulColor = sead::Color4f::cWhite;

    mProgramSamplerNum = 0;
    mFlags = 1;
}

void ColorCorrection::setBrightness(f32 brightness) {
    if (mBrightness.ref() == brightness)
        return;

    mBrightness = brightness;

    // The brightness curve only takes part in the colour correction while the value is not the
    // neutral one, which changes the program the effect is drawn with.
    const bool is_active = brightness != 1.0f;
    if (is_active != ((mFlags & cFlagBrightnessActive) != 0)) {
        mFlags = is_active ? (mFlags | cFlagBrightnessActive) : (mFlags & ~cFlagBrightnessActive);
        mFlags |= cFlagProgramDirty;
    }
    mFlags |= cFlagLutDirty;
}

}  // namespace agl::pfx
