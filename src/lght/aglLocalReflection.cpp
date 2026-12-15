#include "lght/aglLocalReflection.h"

namespace agl::lght {

LocalReflection::SystemParameter::SystemParameter()
    : mReflectionIntensity(1.0f, "reflection_intensity", "リフレクションのインテンシティ", this),
      mReflectionRenderScale(0.25f, "reflection_render_scale", "リフレクションの描画スケール",
                             this),
      mRaymarchLinear(3, "raymarch_linear", "リニア探索の種類", this),
      mRaymarchIter(0, "raymarch_iter", "繰り返し探索の種類", this),
      mEnableMaskPass(true, "enable_mask_pass", "EarlyZ でリフレクションの計算範囲を絞る(必要)",
                      this),
      mEnableReflectCache(true, "enable_reflect_cache",
                          "リフレクションの途中計算結果をテクスチャにキャッシュする", this),
      mEnableHiZ(true, "enable_hi_z", "HiZ を有効", this),
      mEnableRoughness(false, "enable_roughness", "ラフネス(0.0:粗い)によるマスク", this),
      mRoughnessThre(0.0f, "roughness_thre", "ラフネスによる処理のスキップ", this),
      mEnableReverseReproj(true, "enable_reverse_reproj", "リバースリプロジェクションを有効", this),
      mEnableReflectionUv(false, "enable_reflection_uv",
                          "リフレクション座標を出力    ([RG] リフレクションの UV, [B] : 減衰率, "
                          "[A] 1.0: リフレクションあり, 0.0: "
                          "なし)",
                          this),
      mEnableReflectionWeight(true, "enable_reflection_weight",
                              "オクルージョンをアルファ出力 ([RGB] リフレクション, [A] 1.0: "
                              "リフレクションあり, 0.0: なし)",
                              this),
      mOccScale(1.0f, "occ_scale", "オクルージョンのスケール", this),
      mReprojParam(sead::Vector4f(0.1f, 0, 0, 0), "reproj_param", this),
      mReduceFilter(-1, "reduce_filter", this),
      mEnableGausianBlur(true, "enable_gausian_blur", this),
      mGaussianType(0, "gaussian_type", this), mBlurKernelType2(5, "blur_kernel_type2", this),
      mUseDepthLinearFilter(false, "use_depth_linear_filter", this),
      mFilterParam0(1.0f, "filter_param0", "Reduce Alpha の pow", this),
      mFilterParam1(0.1f, "filter_param1", "Reduce Alpha の 閾値", this),
      mFilterParam2(1.0f, "filter_param2", "Reduce Alpha のスケール", this),
      mFilterParam3(1.0f, "filter_param3", "ガウシアンブラー後のスケール", this),
      mDepthFilterLinear(false, "depth_filter_linear",
                         "デプスバッファのMin-Maxフィルタ処理の際にリニアで参照", this),
      mFilterNum(1, "filter_num", "フィルタの繰り返しの回数", this),
      mEnablePullLinear(false, "enable_pull_linear", "Pull でバイリニアフィルタを有効", this),
      mEnablePushLinear(true, "enable_push_linear", "Push でバイリニアフィルタを有効", this),
      mEnableReverseFilter(false, "enable_reverse_filter", "縮小・膨張フィルタを逆から適用", this),
      mForceDepth2Normal(true, "force_depth2normal", "リニアデプスによる法線バッファ生成を強制",
                         this),
      mNormalBufferScale(
          -1.0f, "normal_buffer_scale",
          "リニアデプスから生成する法線バッファのスケール値(0.0 以下だと、描画スケールを利用)",
          this),
      mEnableDepthMinMax(false, "enable_depth_min_max", "デプスバッファの Min-Max を作成", this),
      mDepthMinMaxMipNum(3, "depth_min_max_mip_num", "デプスバッファの Min-Max のミップレベル",
                         this),
      mDepthMinMaxThre(0.01f, "depth_min_max_thre", "デプスバッファによるエッジ判定の閾値", this),
      mReflectionMipNum(1, "reflection_mip_num", "生成するリフレクションのミップレベル", this),
      mNormalTextureMode(2, "normal_texture_mode", "入力する法線バッファのモード", this),
      mDepthHitThre(2e-05f, "depth_hit_thre", "デプスの許容値が小さい方", this),
      mDepthHitEndThre(50.0f, "depth_hit_end_thre", "レイヒット誤差の指数のスケール", this),
      mDepthHitBeginDst(10.0f, "depth_hit_begin_dst", "レイヒット誤差の基数", this),
      mRayMarchScale(0.75f, "ray_march_scale", "レイマーチのレイのスケール", this),
      mMaxViewDistance(50.0f, "max_view_distance", "計算する最大距離", this),
      mViewDistancePow(2.0f, "view_distance_pow", "距離減衰(pow)", this),
      mEnableRayJitter(false, "enable_ray_jitter", "レイのジッタリングを有効", this),
      mRayMarchLoopType(1, "ray_march_loop_type", "レイマーチのループの種類", this),
      mEnableTempFilter(false, "enable_temp_filter", "Temporal Filtering を有効", this),
      mWeightScale(1.0f, "weight_scale", "重みのスケール", this),
      mPreBlendWeight(0.25f, "pre_blend_weight", "前フレームの重み(0:今だけ,1.0:以前だけ)", this),
      mF0(0.5f, "f0", "f0", this), mFresnelThre(0.5f, "fresnel_thre", "フレネルの閾値", this),
      mMaskNormalWeightThre(0.25f, "mask_normal_weight_thre", "法線が上を向いている度合いの閾値",
                            this) {}

LocalReflection::SystemParameter::~SystemParameter() = default;

LocalReflection::UserParameter::UserParameter()
    : mEnable(false, "enable", "有効", this),
      mEnablePlanarReflection(false, "enable_planar_reflection", "平面反射を有効", this),
      mPlaneYHeight(0.0f, "plane_y_height", "Y 方向の平面の高さ", this),
      mEnableReflColor(true, "enable_refl_color", "リフレクションカラーを有効", this),
      mUseRGBA8ReflectionBuffer(true, "use_RGBA8_refrection_buffer",
                                "リフレクションバッファをR8G8B8A8使用", this),
      mUsePreColorBufferReduce(true, "use_PreColorBufferReduce", "PreColorBufferをさらに縮小",
                               this),
      mUsePreColorBufferBlur(true, "use_PreColorBufferBlur", "PreColorBufferをぼかす", this) {}

LocalReflection::UserParameter::~UserParameter() = default;

// NON_MATCHING: register allocation and stack frame layout differ; the logic is identical.
LocalReflection::ColorBufferMip::~ColorBufferMip() {
    if (mColorBufferMem.isValid()) {
        mColorBufferMem.deleteGPUMemBlock();
        mColorBufferMem.invalidate();
        if (mColorBuffer != nullptr)
            delete mColorBuffer;
    } else if (mColorBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mColorBuffer);
    }

    mColorBuffer = nullptr;
    mDepthBufferMem.invalidate();
}

// NON_MATCHING: only the instruction schedule differs; the same values are written to the same
// offsets.
LocalReflection::Context::Context() : _0(0), _4(0), _6(0), _8(-1.0f, -1.0f) {}

// NON_MATCHING: only register allocation and the instruction schedule differ; the members are
// destroyed in the same order with the same calls.
LocalReflection::Context::~Context() = default;

}  // namespace agl::lght
