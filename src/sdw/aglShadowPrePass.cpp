#include "sdw/aglShadowPrePass.h"

#include "detail/aglRootNode.h"

namespace agl::sdw {

ShadowPrePass::Context::Context() {}

// NON_MATCHING: the register allocation and the stack frame differ (the original keeps one more
// member address live across the calls); the order of the destructor calls is identical.
ShadowPrePass::Context::~Context() {}

ShadowPrePass::ShadowPrePass()
    : utl::IParameterIO("aglshpp", 0), mFlags(0), mIsEnable(true, "is_enable", "有効", &mParamObj),
      mResolutionMode(0, "resolutionMode", "バッファ解像度", &mParamObj),
      mScreenSpaceBlurType(0, "screenSpaceBlurType", "ブラータイプ", &mParamObj),
      mScreenSpaceBlurWidth(0, "screenSpaceBlurWidth", "ブラーサンプリング数", &mParamObj),
      mScreenSpaceBlurRepNum(1, "mScreenSpaceBlurRepNum", "ブラー回数", &mParamObj),
      mPcfWidth(5.0f, "pcfWidth", "PCFブラー幅", &mParamObj),
      mIsUseStaticDepthShadow(false, "is_useStaticDepthShadow", "静的デプスシャドウを使用",
                              &mParamObj),
      mIsUseDecalAo(false, "is_useDecalAo", "デカールAOを使用", &mParamObj),
      mIsUseDecalTrailSigned(false, "is_UseDecalTrailSigned",
                             "Rチャンネルに符号付きで濃淡を追加描画", &mParamObj),
      mIsUseFarFade(false, "is_useFarFade", "遠距離フェードを使用", &mParamObj),
      mDynamicShadowFarFadeStart(100.0f, "dynamicShadowFarFadeStart",
                                 "動的シャドウ遠距離フェード開始位置", &mParamObj),
      mDynamicShadowFarFadeEnd(1000.0f, "dynamicShadowFarFadeEnd",
                               "動的シャドウ遠距離フェード終了位置", &mParamObj),
      mStaticShadowFarFadeStart(100.0f, "staticShadowFarFadeStart",
                                "静的シャドウ遠距離フェード開始位置", &mParamObj),
      mStaticShadowFarFadeEnd(1000.0f, "staticShadowFarFadeEnd",
                              "静的シャドウ遠距離フェード終了位置", &mParamObj),
      mIsUseDepth2Normal(false, "is_useDepth2Normal", "デプスから法線を生成", &mParamObj),
      mIsUseDepth2NormalBlur(false, "is_useDepth2NormalBlur", "生成した法線を一緒にぼかす",
                             &mParamObj),
      mNormal2ShadowRatio(0.0f, "normal2ShadowRatio", "法線をシャドウに反映する角度", &mParamObj),
      mNormal2ShadowMul(1.0f, "normal2ShadowMul", "法線をシャドウに反映する影濃度", &mParamObj),
      mFaceNormalBias(20.0f, "faceNormalBias", "光源に直行した面のシャドウ補正距離", &mParamObj),
      mIsUseMipLevelBlur(false, "is_useMipLevelBlur", "ミップマップにぼけた絵を生成", &mParamObj),
      mIsUseMipLevelBlurReduce(false, "is_useMipLevelBlurReduce",
                               "ミップマップのぼけを縮小して生成", &mParamObj),
      mMipBlurWidth(0, "mipBlurWidth", "ミップマップのブラーサンプリング数", &mParamObj),
      mMipBlurRepNum(1, "mipBlurRepNum", "ミップマップのブラー回数", &mParamObj),
      mIsUsePreCombSsao(false, "is_usePreCombSsao", "SSAOを一緒にぼかす", &mParamObj),
      mIsUseFarDepthTest(false, "is_useFarDepthTest", "指定Z座標でデプステスト", &mParamObj),
      mIsFarDepthTestDist(1000.0f, "is_farDepthTestDist", "デプステストを行うZ座標", &mParamObj),
      mIsPcfShaderType(0, "is_PcfShaderType", "PCF設定", &mParamObj),
      mIsPcfSampleNum(0, "is_PcfSampleNum", "PCFサンプリング数設定", &mParamObj) {
    addObj(&mParamObj, "ShadowPrePass");
    detail::RootNode::setNodeMeta(this, "Icon=EFFECT");

    mIsEnable = true;

    mPcfSampleNum = 0;
    mScale = sead::Vector4f::ones;
    mViewIndexToggle = 0;
}

ShadowPrePass::~ShadowPrePass() {
    mViews.freeBuffer();
    mDebugTexturePage.cleanUp();
}

// NON_MATCHING: identical logic: the same contexts are allocated, the same uniform block is
// declared, created and set up and the same default sampler state is written, in the same order.
// The compiler only allocates registers differently (it keeps the object pointer in a register
// instead of reloading it from the stack) and strength-reduces the cascade loop differently (a
// decrementing counter instead of an incrementing index), so the frame and code size differ.
void ShadowPrePass::initialize(s32 cascade_num, sead::Heap* heap) {
    mViews.tryAllocBuffer(cascade_num, heap, 8);

    for (u32 i = 0; i < static_cast<u32>(mViews.size()); ++i) {
        Context& context = mViews[i];

        if (i == 0) {
            // The first cascade declares the layout the other cascades share.
            context.mUniformBlock.startDeclare(21, heap);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 12, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlock.declare_(UniformBlock::Type_Bool, 3, 0, 1);
            for (s32 j = 0; j < 12; ++j)
                context.mUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        } else {
            context.mUniformBlock.declare(mViews[0].mUniformBlock);
        }
        context.mUniformBlock.create(heap, 2, 1);

        // The first default sampler samples without filtering.
        context.mSampler0.mSamplerObject.mMagFilter = 0;
        context.mSampler0.mSamplerObject.mMinFilter = 0;
        context.mSampler0.mSamplerObject.mMipFilter = 0;
        context.mSampler0.setDirtyFlag(4);

        // The second one clamps and samples beyond the texture as white.
        context.mSampler1.mSamplerObject.mWrapModeS = 5;
        context.mSampler1.mSamplerObject.mWrapModeT = 5;
        context.mSampler1.mSamplerObject.mWrapModeR = 5;
        context.mSampler1.setDirtyFlag(2);
        context.mSampler1.mSamplerObject.mBorderColor[0] = 1.0f;
        context.mSampler1.mSamplerObject.mBorderColor[1] = 1.0f;
        context.mSampler1.mSamplerObject.mBorderColor[2] = 1.0f;
        context.mSampler1.mSamplerObject.mBorderColor[3] = 1.0f;
        context.mSampler1.setDirtyFlag(0x20);
        context.mSampler1.markCompareDirty();
        context.mSampler1.setDirtyFlag(0x10);
        context.mSampler1.mSamplerObject.mCompareFunc = 4;
        context.mSampler1.markCompareDirty();
        context.mSampler1.setDirtyFlag(0x10);

        context.mSampler2 = context.mSampler1;

        context.mLightBuffer = nullptr;
        context.mLightBufferTemp = nullptr;
        context.mHalfLightBufferTemp[0] = nullptr;
        context.mHalfLightBufferTemp[1] = nullptr;
        context.mShadowBufferDirty = false;
        context.mShadowBufferReleased = false;
        context.mShadowBufferKey = 0xffffffff;
        context.mpDepthSampler0 = nullptr;
        context.mpDepthSampler1 = nullptr;
        context.mShadowBufferScale = 1.0f;
    }

    mDebugTexturePage.setUp(cascade_num, "ShadowPrePass", heap);
}

// NON_MATCHING: identical logic and field writes; the compiler folds the base alignment into the
// address arithmetic of the view offset in a different place and allocates the loop registers
// differently, so the frame and the code size differ.
void ShadowPrePass::calc() {
    const u8 view_index = 1 - mViewIndexToggle;
    mViewIndexToggle = view_index;

    const u32 cascade_num = static_cast<u32>(mViews.size());
    Context* context = mViews.getBufferPtr();
    for (u32 i = 0; i < cascade_num; ++i, ++context) {
        context->mUniformBlock.mViewIndex = view_index;
        context->mUniformBlock.mGpuAddr =
            context->mUniformBlock.mMemAddr.getAlignmentAddress() +
            view_index * context->mUniformBlock.mViewStride * context->mUniformBlock.mStride;
    }
}

}  // namespace agl::sdw
