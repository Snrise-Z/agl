#include "postfx/aglGlareFilter.h"
#include "utility/aglParameterObj.h"

namespace agl::pfx {

GlareFilterParameter::GlareFilterParameter() {}

GlareFilterParameter::~GlareFilterParameter() = default;

void GlareFilterParameter::initialize(utl::IParameterObj* param_obj, sead::Heap* heap) {
    mGlareType.init(0, "glare_type", "グレア模様の種類", param_obj);
    mIsReduceSeedRender.init(true, "is_reduce_seed_render", "種描画を縮小バッファでやる",
                             param_obj);
    mIsReduceMergeBuf.init(true, "is_reduce_merge_buf", "グレアバッファをさらに縮小でやる",
                           param_obj);
    mIsDepth16.init(true, "is_depth_16", "Depth16", param_obj);
    mMergeIdx.init(1, "merge_idx", "合成する縮小バッファ番号", param_obj);
    mSeedIdx.init(1, "seed_idx", "種描画縮小バッファ番号", param_obj);
    mIsEnableLag.init(false, "is_enable_lag", "残像有効", param_obj);
    mLagDamp.init(0.9f, "lag_damp", "残像の減衰", param_obj);
    mLagColor.init(sead::Color4f(1.0f, 0.9f, 0.8f, 1.0f), "lag_color", "残像の色", param_obj);
    mAnamorphicSpikeIdx.init(6, "anamorphic_spike_idx", "スミアの長さ番号", param_obj);
    mAnamorphicColor.init(sead::Color4f(0.93f, 0.91f, 0.96f, 1.0f), "anamorphic_color", "色",
                          param_obj);
}

}  // namespace agl::pfx
