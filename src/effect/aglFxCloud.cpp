#include "effect/aglFxCloud.h"

namespace agl::fx {

// NON_MATCHING: the compiler orders the independent stores that initialize the tail fields and the
// fog colour differently; the constructed members and their values are identical.
Cloud::Cloud()
    : agl::utl::IParameterIO("aglclwd", 0), mIsEnable(true, "IsEnable", "有効", &mParameterObj),
      mIsDrawReduceBuffer(true, "mIsDrawReduceBuffer", "縮小バッファに描く", &mParameterObj),
      mIsDisableFarClip(true, "mIsDisableFarClip", "farクリップ無効", &mParameterObj),
      mIsDisableDepthTest(false, "mIsDisableDepthTest", "デプステスト無効", &mParameterObj),
      mIsSyncSunPosition(false, "mIsSyncSunPosition ", "太陽位置を連動", &mParameterObj),
      mDrawOrder(0, "mDrawOrder", "雲の描画順", &mParameterObj),
      mCloudColorScale(1.0f, "mCloudColorScale", "雲の色倍率", &mParameterObj),
      mFogColor(sead::Color4f(0.5f, 0.5f, 0.5f, 0.0f), "mFogColor", "フォグカラー", &mParameterObj),
      mFogNear(5000.0f, "mFogNear", "フォグNear", &mParameterObj),
      mFogFar(20000.0f, "mFogFar", "フォグFar", &mParameterObj),
      mAttenuationForSky(1.0f, "mAttenuationForSky", "空に対する減衰", &mParameterObj),
      mSunOccBufSize(8, "mSunOccBufSize", "太陽遮蔽バッファサイズ", &mParameterObj) {
    addObj(&mParameterObj, "Cloud");
    addObj(&mCloudParam[0].mParameterObj, "CloudParam0");
    addObj(&mCloudParam[1].mParameterObj, "CloudParam1");
    addObj(&mCloudParam[2].mParameterObj, "CloudParam2");

    mReduceBufferScale = sead::Vector2f(0.5f, 0.5f);
    mCloudScrollSpeed.set(1.0f, 1.0f);
    mCloudDrawParam = 0;
    mIsCloudTextureValid = false;

    for (s32 i = 0; i < 3; ++i)
        for (s32 j = 0; j < 6; ++j)
            mCloudParam[i].mPointers[j] = nullptr;

    mCloudTextureNum = 0;
    mSunOccTexScale = mSunOccBufSize.ref();
    mIsForceReduceBuffer = false;
}

// NON_MATCHING: the compiler schedules the independent destructor calls (debug page clean-up,
// vertex buffers, GPU memory blocks) in a different order; the same objects are destroyed.
Cloud::~Cloud() {
    if (mIsSunOccAllocated)
        freeSunOccRenderTexture();

    if (mpContexts) {
        delete[] mpContexts;
        mpContexts = nullptr;
        mContextNum = 0;
    }

    mVertexMemBlock.freeBuffer();
    mIndexMemBlock.freeBuffer();
    mSunOccVertexMemBlock.freeBuffer();
    mSunOccIndexMemBlock.freeBuffer();
}

void Cloud::freeSunOccRenderTexture() const {
    mIsSunOccAllocated = false;

    for (s32 i = 0; i < 2; ++i) {
        if (mContext[i].mpTextureData) {
            delete mContext[i].mpTextureData;
            mContext[i].mpTextureData = nullptr;
        }

        if (mContext[i].mMemAddr.isValid()) {
            mContext[i].mMemAddr.deleteGPUMemBlock();
            mContext[i].mMemAddr.invalidate();
        }
    }
}

}  // namespace agl::fx
