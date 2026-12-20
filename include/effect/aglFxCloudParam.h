#pragma once

#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglTextureData.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace agl::fx {

class Cloud;

/// Parameters and textures shared by every cloud layer.
class CloudParam : public agl::utl::IParameterIO {
public:
    CloudParam();
    ~CloudParam() override;

    /// The parameters the sky manager syncs into the cloud layers every frame.
    agl::utl::Parameter<f32>& getBaseTexScrollSpdX() { return mBaseTexScrollSpdX; }
    agl::utl::Parameter<f32>& getBaseTexScrollSpdY() { return mBaseTexScrollSpdY; }
    agl::utl::Parameter<f32>& getNoiseSpeed1X() { return mNoiseSpeed1X; }
    agl::utl::Parameter<f32>& getNoiseSpeed1Y() { return mNoiseSpeed1Y; }
    agl::utl::Parameter<f32>& getNoiseSpeed2X() { return mNoiseSpeed2X; }
    agl::utl::Parameter<f32>& getNoiseSpeed2Y() { return mNoiseSpeed2Y; }
    agl::utl::Parameter<f32>& getPosDensityChgX() { return mPosDensityChgX; }
    agl::utl::Parameter<f32>& getPosDensityChgY() { return mPosDensityChgY; }
    agl::utl::Parameter<f32>& getPosDensityChgRange() { return mPosDensityChgRange; }
    agl::utl::Parameter<f32>& getPosDensityChgPower() { return mPosDensityChgPower; }

private:
    friend class Cloud;

    agl::utl::ParameterObj mParameterObj;  // 0x1d0

    agl::utl::Parameter<bool> mIsEnable;             // 0x200
    agl::utl::Parameter<s32> mBaseTextureNo;         // 0x220
    agl::utl::Parameter<s32> mNoiseTextureNo;        // 0x240
    agl::utl::Parameter<bool> mbCloudTexBlend;       // 0x260
    agl::utl::Parameter<f32> mCloudTexBlendRate;     // 0x280
    agl::utl::Parameter<s32> mBaseTextureNo_Blend;   // 0x2a0
    agl::utl::Parameter<s32> mNoiseTextureNo_Blend;  // 0x2c0
    agl::utl::Parameter<f32> mScatterHeight;         // 0x2e0
    agl::utl::Parameter<f32> mScatterAmb;            // 0x300
    agl::utl::Parameter<f32> mSunOccChkSize;         // 0x320
    agl::utl::Parameter<f32> mDarkSideNoiseParam;    // 0x340
    agl::utl::Parameter<f32> mLightSideNoiseParam;   // 0x360
    agl::utl::Parameter<f32> mDebugParam0;           // 0x380
    agl::utl::Parameter<f32> mDebugParam1;           // 0x3a0
    agl::utl::Parameter<f32> mDebugParam2;           // 0x3c0
    agl::utl::Parameter<f32> mDebugParam3;           // 0x3e0
    agl::utl::Parameter<f32> mDistotion;             // 0x400
    agl::utl::Parameter<f32> mDensity;               // 0x420
    agl::utl::Parameter<f32> mNoiseSpeedMaster;      // 0x440
    agl::utl::Parameter<f32> mNoiseSpeed1X;          // 0x460
    agl::utl::Parameter<f32> mNoiseSpeed1Y;          // 0x480
    agl::utl::Parameter<f32> mNoiseSpeed2X;          // 0x4a0
    agl::utl::Parameter<f32> mNoiseSpeed2Y;          // 0x4c0
    agl::utl::Parameter<f32> mNoiseScale1;           // 0x4e0
    agl::utl::Parameter<f32> mNoiseScale2;           // 0x500
    agl::utl::Parameter<f32> mNoiseDensity1;         // 0x520
    agl::utl::Parameter<f32> mNoiseDensity2;         // 0x540
    agl::utl::Parameter<f32> mEmbossWidth;           // 0x560
    agl::utl::Parameter<f32> mEmbossDensity;         // 0x580
    agl::utl::Parameter<f32> mHilightPower;          // 0x5a0
    agl::utl::Parameter<f32> mShadowPower;           // 0x5c0
    agl::utl::Parameter<f32> mHighlightRange;        // 0x5e0
    agl::utl::Parameter<f32> mHighlightAmbient;      // 0x600
    agl::utl::Parameter<f32> mAlphaMul;              // 0x620
    agl::utl::Parameter<f32> mAlphaThreshold;        // 0x640

    agl::utl::Parameter<sead::Color4f> mBacklightColor;  // 0x660
    agl::utl::Parameter<f32> mBacklightPower;            // 0x688
    agl::utl::Parameter<f32> mBacklightRange;            // 0x6a8
    agl::utl::Parameter<f32> mBacklightParam0;           // 0x6c8
    agl::utl::Parameter<f32> mBacklightParam1;           // 0x6e8
    agl::utl::Parameter<sead::Color4f> mBaseColor;       // 0x708
    agl::utl::Parameter<sead::Color4f> mHilightColor;    // 0x730
    agl::utl::Parameter<sead::Color4f> mShadowColor;     // 0x758

    agl::utl::Parameter<f32> mBaseColorIntensity;     // 0x780
    agl::utl::Parameter<f32> mHilightColorIntensity;  // 0x7a0
    agl::utl::Parameter<f32> mShadowColorIntensity;   // 0x7c0
    agl::utl::Parameter<f32> mBaseTexScale;           // 0x7e0
    agl::utl::Parameter<f32> mBaseTexScrollSpdX;      // 0x800
    agl::utl::Parameter<f32> mBaseTexScrollSpdY;      // 0x820
    agl::utl::Parameter<f32> mSkyScale;               // 0x840
    agl::utl::Parameter<f32> mSkyHeight;              // 0x860
    agl::utl::Parameter<f32> mSunPosX;                // 0x880
    agl::utl::Parameter<f32> mSunPosY;                // 0x8a0
    agl::utl::Parameter<f32> mFarUVPow;               // 0x8c0
    agl::utl::Parameter<f32> mFarUVMul;               // 0x8e0
    agl::utl::Parameter<f32> mFarDensityChgStart;     // 0x900
    agl::utl::Parameter<f32> mFarDensityChgEnd;       // 0x920
    agl::utl::Parameter<f32> mFarDensityChgPower;     // 0x940
    agl::utl::Parameter<f32> mFarAlphaChgStart;       // 0x960
    agl::utl::Parameter<f32> mFarAlphaChgEnd;         // 0x980
    agl::utl::Parameter<f32> mFarAlphaChgPower;       // 0x9a0
    agl::utl::Parameter<f32> mFarDistotionChgStart;   // 0x9c0
    agl::utl::Parameter<f32> mFarDistotionChgEnd;     // 0x9e0
    agl::utl::Parameter<f32> mFarDistotionChgPower;   // 0xa00
    agl::utl::Parameter<f32> mPosDensityChgX;         // 0xa20
    agl::utl::Parameter<f32> mPosDensityChgY;         // 0xa40
    agl::utl::Parameter<f32> mPosDensityChgRange;     // 0xa60
    agl::utl::Parameter<f32> mPosDensityChgPower;     // 0xa80
    agl::utl::Parameter<bool> mUseProcedualTexture;   // 0xaa0
    agl::utl::Parameter<bool> mUseScatter;            // 0xac0
    agl::utl::Parameter<bool> mUseDebugDispSun;       // 0xae0

    agl::TextureData mBaseTextureData;              // 0xb00
    agl::TextureData mBaseTextureDataBlend;         // 0xc28
    agl::TextureSampler mBaseTextureSampler;        // 0xd50
    agl::TextureSampler mNoiseTextureSampler;       // 0xec0
    agl::TextureData mNoiseTextureData;             // 0x1030
    agl::TextureData mNoiseTextureDataBlend;        // 0x1158
    agl::TextureSampler mNoiseTextureSamplerBlend;  // 0x1280
    agl::TextureSampler mSubTextureSampler;         // 0x13f0
    agl::TextureSampler mSubTextureSamplerBlend;    // 0x1560

    f32 mSyncedSunPosX;  // 0x16d0, written by Cloud::setSunDir()
    f32 mSyncedSunPosY;  // 0x16d4

    /// Six extra values the cloud shader receives as floats. Only reset to zero by the game.
    f64 mExtraShaderValue[6];  // 0x16d8
};

KSYS_CHECK_SIZE_NX150(CloudParam, 0x1708);

}  // namespace agl::fx
