#include "lght/aglLocalReflection.h"

#include <new>
#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadCamera.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadProjection.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadMatrixCalcCommon.h>
#include <prim/seadSafeString.h>
#include <random/seadGlobalRandom.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglTextureDataInitializerRAW.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::lght {

namespace {

/// The program the depth buffer is reduced to the linear depth buffer with.
constexpr s32 cLinearDepthReduceProgramIndex = 164;
/// The program the depth buffer is turned into the normal buffer and the min-max chain with.
constexpr s32 cDepthFilterProgramIndex = 161;
/// The program that draws the mask that limits the reflection pass to the reflecting pixels.
constexpr s32 cReflectionMaskProgramIndex = 158;

/// Draws the indices of an index stream with the vertex attribute and shader that are active.
void drawIndexStream(DrawContext* draw_context, const IndexStream& index_stream) {
    const u32 num_indices = index_stream.getNumIndices();
    if (num_indices == 0)
        return;

    const NVNdrawPrimitive primitive = index_stream.getDrawPrimitive();
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    const NVNbufferAddress addr = nvnBufferGetAddress(index_stream.getBufferObj());
    nvnCommandBufferDrawElements(command_buffer, primitive,
                                 static_cast<NVNindexType>(index_stream.getFormat()), num_indices,
                                 addr);
}

}  // namespace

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

LocalReflection::ColorBufferMip::~ColorBufferMip() {
    release();
}

// NON_MATCHING: only the instruction schedule differs; the same values are written to the same
// offsets.
LocalReflection::Context::Context()
    : mViewIndex(0), mIsInitialized(0), mToggleIndex(0), mJitterIndex(0),
      mJitterOffset(-1.0f, -1.0f) {}

// NON_MATCHING: only register allocation and the instruction schedule differ; the members are
// destroyed in the same order with the same calls.
LocalReflection::Context::~Context() = default;

LocalReflection::LocalReflection() : agl::utl::IParameterIO("agllref", 0) {
    addObj(&mUserParameter, "user_param");
    addObj(&mSystemParameter, "sys_param");
}

LocalReflection::~LocalReflection() {
    finalize();
}

void LocalReflection::finalize() {
    const u32 context_num = static_cast<u32>(mContexts.size());
    for (u32 i = 0; i != context_num; ++i) {
        Context& context = mContexts[i];
        context.mColorBufferMip0.release();
        context.mColorBufferMip1.release();
        context.mColorBufferMip2.release();
        context.mColorBufferMip3.release();
        context.mColorBufferMip4.release();
    }

    mContexts.freeBuffer();

    mJitterTextureMemAddr.deleteGPUMemBlock();
}

void LocalReflection::postRead_() {
    // The reflection always generates its normal buffer from the linear depth.
    mSystemParameter.mForceDepth2Normal = true;
}

// NON_MATCHING: the logic, the call order and the arguments are identical; only the code generation
// differs. The loop over the views keeps the counter and the loop bound in different registers (the
// original widens the counter and compares it for inequality against a copy of the view count, this
// build compares the 32-bit counter against the view count in every iteration) and recomputes the
// address of the uniform blocks of a view from the extended counter instead of keeping it.
void LocalReflection::initialize(s32 view_num, sead::Heap* heap) {
    mContexts.tryAllocBuffer(view_num, heap, 8);

    for (u32 i = 0; i < static_cast<u32>(mContexts.size()); ++i) {
        Context& context = mContexts[i];

        context.mViewIndex = i;
        context.mIsInitialized = 1;

        // The reflection sampler starts out sampling the black two dimensional debug texture.
        context.mSampler4.applyTextureData(
            utl::PrimitiveTexture::instance()->getTextureSampler(2)->getTextureData());
        context.mSampler4.mSamplerObject.mMagFilter = 1;
        context.mSampler4.mSamplerObject.mMinFilter = 1;
        context.mSampler4.mSamplerObject.mMipFilter = 1;
        context.mSampler4.setDirtyFlag(4);
        context.mSampler4.mSamplerObject.mLodClampMin = 0.0f;
        context.mSampler4.mSamplerObject.mLodClampMax = 13.0f;
        context.mSampler4.mSamplerObject.mLodBias = 0.0f;
        context.mSampler4.setDirtyFlag(8);
        context.mpOverrideColorBuffer = nullptr;

        if (i == 0) {
            // The first view declares the layout of the blocks the views share.
            context.mUniformBlocks[0].startDeclare(13, heap);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[0].declare_(UniformBlock::Type_Bool, 1, 0, 1);

            context.mUniformBlocks[1].startDeclare(11, heap);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            context.mUniformBlocks[1].declare_(UniformBlock::Type_Bool, 1, 0, 1);

            for (s32 j = 2; j < 5; ++j) {
                context.mUniformBlocks[j].startDeclare(2, heap);
                context.mUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                context.mUniformBlocks[j].declare_(UniformBlock::Type_Vec2, 1, 0, 1);
            }

            for (s32 j = 0; j < 7; ++j) {
                UniformBlock& block = context.mFilterBlocks[j];
                if (j == 0) {
                    block.startDeclare(2, heap);
                    block.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                    block.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
                } else {
                    block.declare(context.mFilterBlocks[0]);
                }
                block.create(heap, 2, 1);
            }

            for (s32 j = 0; j < 5; ++j) {
                UniformBlock& block = context.mDepthBlocks[j];
                if (j == 0) {
                    block.startDeclare(2, heap);
                    block.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                    block.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
                } else {
                    block.declare(context.mDepthBlocks[0]);
                }
                block.create(heap, 2, 1);
            }
        } else {
            // The other views copy the declarations of the first view.
            for (s32 j = 0; j < 5; ++j)
                context.mUniformBlocks[j].declare(mContexts[0].mUniformBlocks[j]);

            for (s32 j = 0; j < 7; ++j) {
                context.mFilterBlocks[j].declare(mContexts[0].mFilterBlocks[0]);
                context.mFilterBlocks[j].create(heap, 2, 1);
            }

            for (s32 j = 0; j < 5; ++j) {
                context.mDepthBlocks[j].declare(mContexts[0].mDepthBlocks[0]);
                context.mDepthBlocks[j].create(heap, 2, 1);
            }
        }

        for (s32 j = 0; j < 5; ++j)
            context.mUniformBlocks[j].create(heap, 2, 1);
    }

    initializeJitteredTextures_(heap);

    mDebugTexturePage.setUp(view_num, "LocalReflection", heap);
}

// NON_MATCHING: the same calls are made with the same values; only the code generation differs.
// The storage size and the alignment are loaded in the opposite order into different registers and
// the address temporaries sit in different stack slots (the original reuses the slot of the
// temporary address for the texture upload).
void LocalReflection::initializeJitteredTextures_(sead::Heap* heap) {
    // The jitter texture holds one pair of values per texel in the red and green channels.
    constexpr u32 cJitterSize = 8;
    constexpr s32 cJitterTexelNum = cJitterSize * cJitterSize;

    mJitterTextureData.initialize_(
        TextureType::cTextureType_2D, TextureFormat::cTextureFormat_R8_G8_uNorm, cJitterSize,
        cJitterSize, 1, 1, TextureAttribute(0), MultiSampleType(0), true);

    const u32 storage_size = mJitterTextureData.mSurface.mStorageSize;
    const s32 alignment = static_cast<s32>(mJitterTextureData.mSurface.mAlignment);
    GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
    block->allocBuffer_(storage_size, heap, alignment, MemoryAttribute::Default);
    mJitterTextureMemAddr = GPUMemAddrBase(*block, 0);

    // Maps the storage; the values the texture holds are drawn from the generator below.
    mJitterTextureMemAddr.getAlignmentAddress();

    // Draws the two random values of every texel. The original discards them, so the generator is
    // only advanced.
    for (s32 i = 0; i < cJitterTexelNum; ++i) {
        sead::GlobalRandom::instance()->getU32();
        sead::GlobalRandom::instance()->getU32();
    }

    mJitterTextureData.initialize_(
        TextureType::cTextureType_2D, TextureFormat::cTextureFormat_R8_G8_uNorm, cJitterSize,
        cJitterSize, 1, 1, TextureAttribute(0), MultiSampleType(0), true);
    mJitterTextureData.setImagePtr(mJitterTextureMemAddr.getVoidAddr(), 0);
    TextureDataInitializerRAW::copyTileImage(&mJitterTextureData,
                                             mJitterTextureMemAddr.getVoidAddr(), 0);
    mJitterTextureSampler.applyTextureData(mJitterTextureData);

    mJitterTextureSampler.mSamplerObject.mMagFilter = 0;
    mJitterTextureSampler.mSamplerObject.mMinFilter = 0;
    mJitterTextureSampler.mSamplerObject.mMipFilter = 0;
    mJitterTextureSampler.setDirtyFlag(4);
    mJitterTextureSampler.mSamplerObject.mWrapModeS = 1;
    mJitterTextureSampler.mSamplerObject.mWrapModeT = 1;
    mJitterTextureSampler.mSamplerObject.mWrapModeR = 1;
    mJitterTextureSampler.setDirtyFlag(2);
}

void LocalReflection::getPlaneParam_(sead::Vector4f* plane_normal, sead::Vector4f* plane_point,
                                     const sead::Camera& camera) const {
    // The reflection plane is the horizontal plane at the height of the view. The camera matrix
    // turns a camera space direction into a world space one, so the axis is transformed and the
    // image of the camera space origin is removed again to drop the translation of the camera.
    sead::Vector3f up(0.0f, 1.0f, 0.0f);
    up.mul(camera.getMatrix());
    sead::Vector3f origin = sead::Vector3f::zero;
    origin.mul(camera.getMatrix());
    sead::Vector3f normal = up - origin;
    normal.normalize();
    plane_normal->set(normal.x, normal.y, normal.z, 0.0f);

    // The point of the plane the reflection starts from: the position of the camera with the
    // height of the plane.
    sead::Vector3f camera_pos;
    camera.getWorldPosByMatrix(&camera_pos);
    const f32 plane_height = mUserParameter.mPlaneYHeight.ref();
    sead::Vector3f point;
    point.setMul(camera.getMatrix(), sead::Vector3f(camera_pos.x, plane_height, camera_pos.z));
    plane_point->set(point.x, point.y, point.z, plane_height);
}

// NON_MATCHING: the calls, their arguments, the values and the order of the stores are identical.
// The four by four matrix products are not inlined and vectorized here: their inline cost is a few
// units above the threshold of this build, so they stay calls to sead, which also moves some of
// the projection terms from registers to stack slots.
void LocalReflection::calcView(s32 view_index, const sead::Camera& camera,
                               const sead::Projection& projection) {
    if (!mUserParameter.mEnable.ref())
        return;

    // The view index selects the context of the view; an out-of-range index falls back to the
    // context of the first view.
    Context* context_ptr = &mContexts[0];
    if (static_cast<u32>(view_index) < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    // The rays are jittered over the four corners of a pixel while the temporal filter averages
    // the frames they produce; without the filter the jitter stays at zero.
    if (mSystemParameter.mEnableTempFilter.ref()) {
        const u8 jitter_index = context.mJitterIndex;
        context.mJitterOffset.x = (jitter_index & 1) == 0 ? -1.0f : 1.0f;
        context.mJitterOffset.y = jitter_index < 2 ? -1.0f : 1.0f;
    } else {
        context.mJitterOffset = sead::Vector2f::zero;
    }
    context.mJitterIndex = static_cast<u8>((context.mJitterIndex + 1) & 3);

    // The two temporal buffers of a view alternate every frame.
    context.mToggleIndex = static_cast<u8>(1 - context.mToggleIndex);

    for (s32 i = 0; i < 5; ++i) {
        UniformBlock& block = context.mUniformBlocks[i];
        block.mViewIndex = context.mToggleIndex;
        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewStride * context.mToggleIndex * block.mStride);
        block.mGpuAddr = addr.getAlignmentAddress();
    }

    for (s32 i = 0; i < 7; ++i) {
        UniformBlock& block = context.mFilterBlocks[i];
        block.mViewIndex = context.mToggleIndex;
        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewStride * context.mToggleIndex * block.mStride);
        block.mGpuAddr = addr.getAlignmentAddress();
    }

    for (s32 i = 0; i < 5; ++i) {
        UniformBlock& block = context.mDepthBlocks[i];
        block.mViewIndex = context.mToggleIndex;
        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewStride * context.mToggleIndex * block.mStride);
        block.mGpuAddr = addr.getAlignmentAddress();
    }

    // The frustum of the view and the terms of its projection.
    context.mViewFrustumCulling.update(camera.getMatrix(), projection);

    const cull::ViewFrustumCulling& frustum = context.mViewFrustumCulling;
    const f32 tan_half_fovy = frustum.mTanHalfFovy;
    const f32 fovy_aspect = frustum.mAspect * tan_half_fovy;
    const f32 near = frustum.mNearDistance;
    const f32 far = frustum.mFarDistance;
    const f32 depth_length = far - near;
    const f32 proj_offset_x = frustum.mOffset.x * 2.0f * frustum.mAspect * tan_half_fovy;
    const f32 proj_offset_y = frustum.mOffset.y * 2.0f * tan_half_fovy;
    const sead::Vector2f proj_scale(fovy_aspect, tan_half_fovy);
    const sead::Vector2f proj_offset(proj_offset_x, proj_offset_y);
    const sead::Vector2f inv_proj_offset(-proj_offset_x / fovy_aspect,
                                         -proj_offset_y / tan_half_fovy);

    // The projection matrix the shader unprojects the depth with and its inverse.
    const sead::Matrix44f proj_mtx = projection.getProjectionMatrix();
    sead::Matrix44f inv_proj_mtx;
    sead::Matrix44CalcCommon<f32>::inverse(inv_proj_mtx, proj_mtx);

    // The normal and the point of the reflection plane of the view.
    sead::Vector4f plane_normal = sead::Vector4f::zero;
    sead::Vector4f plane_point = sead::Vector4f::zero;
    getPlaneParam_(&plane_normal, &plane_point, camera);

    const sead::Matrix34f view_mtx = camera.getMatrix();
    // The original computes the world matrix of the camera here without using it afterwards.
    sead::Matrix34f world_mtx;
    sead::Matrix34CalcCommon<f32>::inverse(world_mtx, view_mtx);

    // The view-projection matrix of the view. The history of the temporal filter holds the
    // previous frame, so the reprojection maps the current view into the previous one.
    sead::Matrix44f inv_view_proj;
    inv_view_proj.setMul(proj_mtx, view_mtx);
    sead::Matrix44CalcCommon<f32>::inverse(inv_view_proj, inv_view_proj);

    sead::Matrix44f reproj;
    reproj.setMul(context.mViewProjectionMatrix, inv_view_proj);

    context.mViewProjectionMatrix.setMul(proj_mtx, view_mtx);

    // The reprojection works in texture space: the texture coordinate of the current view is a
    // clip position and the clip position of the previous view is a texture coordinate again.
    const sead::Matrix44f uv_to_ndc(2.0f, 0.0f, 0.0f, -1.0f, 0.0f, -2.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                    2.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    const sead::Matrix44f ndc_to_uv(0.5f, 0.0f, 0.0f, 0.5f, 0.0f, -0.5f, 0.0f, 0.5f, 0.0f, 0.0f,
                                    0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f);
    sead::Matrix44f reproj_clip;
    reproj_clip.setMul(ndc_to_uv, reproj);
    sead::Matrix44f reproj_uv;
    reproj_uv.setMul(reproj_clip, uv_to_ndc);

    // The depth coefficients of the texture coordinate rows of the reprojection.
    const sead::Vector4f reproj_depth(reproj_uv.m[0][2], reproj_uv.m[1][2], reproj_uv.m[3][2],
                                      0.0f);

    // The view, camera and reflection block of the view.
    {
        UniformBlock& block = context.mUniformBlocks[0];
        block.dcbz(0);
        block.setData_(block.mGpuAddr, 0, &proj_mtx, 0, 4);
        block.setData_(block.mGpuAddr, 1, &inv_proj_mtx, 0, 4);
        block.setData_(block.mGpuAddr, 2, &reproj_uv, 0, 4);
        block.setData_(block.mGpuAddr, 3, &reproj_depth, 0, 1);
        block.setData_(block.mGpuAddr, 4, &mSystemParameter.mReprojParam.ref(), 0, 1);
        block.setData_(block.mGpuAddr, 5, &proj_scale, 0, 1);
        block.setData_(block.mGpuAddr, 6, &proj_offset, 0, 1);
        block.setData_(block.mGpuAddr, 7, &inv_proj_offset, 0, 1);
        const f32 inv_depth_length = 1.0f / depth_length;
        const f32 near_ratio = near / depth_length;
        block.setData_(block.mGpuAddr, 8, &near, 0, 1);
        block.setData_(block.mGpuAddr, 9, &far, 0, 1);
        block.setData_(block.mGpuAddr, 10, &depth_length, 0, 1);
        block.setData_(block.mGpuAddr, 11, &inv_depth_length, 0, 1);
        block.setData_(block.mGpuAddr, 12, &near_ratio, 0, 1);

        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewStride * block.mViewIndex * block.mStride);
        addr.flushCPUCache(block.mSize);
    }

    // The reflection block of the view: the parameters of the ray march, the reflection plane and
    // the weight of the reflection.
    {
        UniformBlock& block = context.mUniformBlocks[1];
        block.dcbz(0);

        const sead::Vector4f ray_march(
            mSystemParameter.mDepthHitThre.ref(), mSystemParameter.mRayMarchScale.ref(),
            mSystemParameter.mDepthHitEndThre.ref(), mSystemParameter.mDepthHitBeginDst.ref());
        block.setData_(block.mGpuAddr, 0, &ray_march, 0, 1);

        const sead::Vector4f weight(
            mSystemParameter.mReflectionIntensity.ref(), mSystemParameter.mOccScale.ref(),
            mSystemParameter.mPreBlendWeight.ref(), mSystemParameter.mWeightScale.ref());
        block.setData_(block.mGpuAddr, 1, &weight, 0, 1);
        block.setData_(block.mGpuAddr, 2, &plane_normal, 0, 1);
        block.setData_(block.mGpuAddr, 3, &plane_point, 0, 1);

        const f32 max_view_distance = mSystemParameter.mMaxViewDistance.ref();
        block.setData_(block.mGpuAddr, 4, &max_view_distance, 0, 1);
        const f32 view_distance_pow = mSystemParameter.mViewDistancePow.ref();
        block.setData_(block.mGpuAddr, 5, &view_distance_pow, 0, 1);
        const f32 mask_normal_weight_thre = mSystemParameter.mMaskNormalWeightThre.ref();
        block.setData_(block.mGpuAddr, 7, &mask_normal_weight_thre, 0, 1);
        const f32 roughness_thre = mSystemParameter.mRoughnessThre.ref();
        block.setData_(block.mGpuAddr, 8, &roughness_thre, 0, 1);
        const f32 f0 = mSystemParameter.mF0.ref();
        block.setData_(block.mGpuAddr, 9, &f0, 0, 1);
        const f32 fresnel_thre = mSystemParameter.mFresnelThre.ref();
        block.setData_(block.mGpuAddr, 10, &fresnel_thre, 0, 1);

        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewStride * block.mViewIndex * block.mStride);
        addr.flushCPUCache(block.mSize);
    }

    // The depth threshold the min-max chain of the view starts from.
    {
        UniformBlock& block = context.mUniformBlocks[4];
        block.dcbz(0);
        const sead::Vector4f depth_min_max(mSystemParameter.mDepthMinMaxThre.ref(), 0.0f, 0.0f,
                                           0.0f);
        block.setData_(block.mGpuAddr, 0, &depth_min_max, 0, 1);

        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewStride * block.mViewIndex * block.mStride);
        addr.flushCPUCache(block.mSize);
    }
}

// NON_MATCHING: the logic, the order of the calls and their arguments are identical; only the code
// generation differs. The frame this build allocates is smaller because the six texture names are
// built in one reused stack slot where the original gives each of them its own, the working values
// are assigned to different registers (so the original keeps the mask texture in a register and
// the normal texture on the stack where this build does the opposite) and independent stores and
// conversions are scheduled in a different order.
void LocalReflection::draw(DrawContext* draw_context, s32 view_index,
                           const RenderBuffer& render_buffer, const TextureData& depth_buffer,
                           const TextureData* mask_buffer, const TextureData* normal_buffer,
                           bool force_depth_normal) {
    if (!mUserParameter.mEnable.ref())
        return;

    // The reflection buffers are rendered at a scale of the areas the view is drawn into.
    const sead::BoundBox2f& area = render_buffer.getPhysicalArea();
    const f32 render_scale = mSystemParameter.mReflectionRenderScale.ref();
    const u32 width = static_cast<u32>((area.getMax().x - area.getMin().x) * render_scale);
    const u32 height = static_cast<u32>((area.getMax().y - area.getMin().y) * render_scale);

    // The view index selects the context of the view; an out-of-range index falls back to the
    // context of the first view.
    Context* context_ptr = &mContexts[0];
    if (static_cast<u32>(view_index) < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    // The channels the reflection pass writes select the format of the reflection buffer.
    TextureFormat format;
    if (mSystemParameter.mEnableReflectionUv.ref())
        format = TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm;
    else if (mSystemParameter.mEnableReflectionWeight.ref())
        format = mUserParameter.mUseRGBA8ReflectionBuffer.ref() ?
                     TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm :
                     TextureFormat::cTextureFormat_R16_G16_B16_A16_float;
    else
        format = TextureFormat::cTextureFormat_R11_G11_B10_float;

    // The reflection target of the view.
    context.mColorBufferMip3.mAllocateType = 0;
    context.mColorBufferMip3.mColorBuffer = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, sead::SafeString("lr::reflection"), format, width, height,
        static_cast<u32>(mSystemParameter.mReflectionMipNum.ref()), nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    // The renderer reads the reflection with the mip level the reflection pass generated.
    context.mSampler4.applyTextureData(*context.mColorBufferMip3.mColorBuffer);
    const f32 reflection_mip_level = static_cast<f32>(mSystemParameter.mReflectionMipNum.ref());
    context.mSampler4.mSamplerObject.mLodClampMin = reflection_mip_level;
    context.mSampler4.mSamplerObject.mLodClampMax = reflection_mip_level;
    context.mSampler4.mSamplerObject.mLodBias = 0.0f;
    context.mSampler4.setDirtyFlag(8);

    // Without a pre-color buffer there is nothing to reflect this frame, so the reflection buffer
    // is only cleared.
    if (context.mColorBufferMip0.mColorBuffer == nullptr &&
        context.mpOverrideColorBuffer == nullptr) {
        // The original sets up the render target of the clear exactly the way it sets up the one
        // of the history buffer below.
        context.mRenderTargetColor.applyTextureData(*context.mColorBufferMip3.mColorBuffer);
        context.mRenderTargetColor.setArraySlice(0);
        context.mRenderTargetColor.setMipLevel(0);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);

        const TextureData& target = *context.mColorBufferMip3.mColorBuffer;
        const u32 target_width = sead::Mathu::max(static_cast<u32>(target.getWidth()), 1u);
        const u32 target_height =
            sead::Mathi::max(target.getMinHeight_(), static_cast<s32>(target.getHeight()));
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(static_cast<f32>(target_width), static_cast<f32>(target_height)));
        context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, target_width, target_height);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);

        sead::GraphicsContext graphics_context;
        // The clear only writes the colour channels: the depth, stencil and alpha tests, the
        // blending and the face culling are turned off.
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setAlphaTestEnable(false);
        graphics_context.setStencilTestEnable(false);
        graphics_context.setBlendEnable(0, false);
        graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));
        // The alpha channel is only written when the reflection stores its weight in it.
        graphics_context.setColorMask(
            (graphics_context.getColorMask() & ~0xFu) |
            (0x7u | (static_cast<u32>(mSystemParameter.mEnableReflectionWeight.ref()) << 3)));
        graphics_context.apply(draw_context);

        context.mRenderBuffer.clear(draw_context, 0, sead::FrameBuffer::cColor,
                                    sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
        context.mRenderTargetColor.invalidateGPUCache(draw_context);
        return;
    }

    // The temporal filter keeps the reflection of the previous frame in the history buffer of the
    // view; it is rebuilt when its size no longer matches the reflection.
    TextureData* history = context.mColorBufferMip8.mColorBuffer;
    if (mSystemParameter.mEnableTempFilter.ref()) {
        bool has_history = history != nullptr;
        if (has_history) {
            const u32 history_width = sead::Mathu::max(static_cast<u32>(history->getWidth()), 1u);
            const u32 history_height =
                sead::Mathi::max(history->getMinHeight_(), static_cast<s32>(history->getHeight()));
            has_history = history_width == width && history_height == height;
        }

        if (!has_history) {
            if (history != nullptr)
                context.mColorBufferMip8.release();

            context.mColorBufferMip8.mAllocateType = 1;
            context.mColorBufferMip8.mColorBuffer =
                utl::DynamicTextureAllocator::instance()->allocWithoutContext(
                    draw_context, sead::SafeString("lr::history"),
                    mSystemParameter.mEnableReflectionWeight.ref() ?
                        TextureFormat::cTextureFormat_R16_G16_B16_A16_float :
                        TextureFormat::cTextureFormat_R11_G11_B10_float,
                    width, height, 1, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true, false);

            context.mRenderTargetColor.applyTextureData(*context.mColorBufferMip8.mColorBuffer);
            context.mRenderTargetColor.setArraySlice(0);
            context.mRenderTargetColor.setMipLevel(0);
            context.mRenderBuffer.setRenderTargetColorNullAll();
            context.mRenderBuffer.setRenderTargetDepth(nullptr);
            context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);

            const TextureData& target = *context.mColorBufferMip8.mColorBuffer;
            const u32 target_width = sead::Mathu::max(static_cast<u32>(target.getWidth()), 1u);
            const u32 target_height =
                sead::Mathi::max(target.getMinHeight_(), static_cast<s32>(target.getHeight()));
            context.mRenderBuffer.setVirtualSize(
                sead::Vector2f(static_cast<f32>(target_width), static_cast<f32>(target_height)));
            context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, target_width, target_height);
            context.mRenderBuffer.bind(draw_context);

            sead::Viewport viewport(context.mRenderBuffer);
            viewport.apply(draw_context, context.mRenderBuffer);

            sead::GraphicsContext graphics_context;
            graphics_context.setDepthTestEnable(false);
            graphics_context.setDepthWriteEnable(false);
            graphics_context.setAlphaTestEnable(false);
            graphics_context.setStencilTestEnable(false);
            graphics_context.setBlendEnable(0, false);
            graphics_context.setCullingMode(
                static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));
            graphics_context.setColorMask(graphics_context.getColorMask() | 0xFu);
            graphics_context.apply(draw_context);

            context.mRenderBuffer.clear(draw_context, 0, sead::FrameBuffer::cColor,
                                        sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0);
            context.mRenderTargetColor.invalidateGPUCache(draw_context);
        }
    } else if (history != nullptr) {
        context.mColorBufferMip8.release();
    }

    // The cache holds the reflection pass when the game samples it more than once.
    if (mSystemParameter.mEnableReflectCache.ref()) {
        context.mColorBufferMip4.mAllocateType = 0;
        context.mColorBufferMip4.mColorBuffer = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("lr::reflect_cache"),
            TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm, width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    }

    // The temporal filter marches through the linear depth of the view, the reflection pass uses
    // the depth buffer of the scene directly.
    const TextureData* depth = &depth_buffer;
    if (mSystemParameter.mEnableTempFilter.ref()) {
        copyLinearDepthBuffer_(draw_context, view_index, depth_buffer);
        depth = context.mColorBufferMip7.mColorBuffer;
    }

    s32 normal_mode = 0;
    if (normal_buffer != nullptr) {
        const s32 mode = mSystemParameter.mNormalTextureMode.ref();
        normal_mode = mode == 2 ? static_cast<s32>(force_depth_normal) : mode;
    }

    // Without a normal buffer of the game, or when the linear depth is forced to be the source of
    // the normals, the reflection builds its own normal buffer out of the linear depth.
    const TextureData* normal = normal_buffer;
    bool own_normal_buffer = false;
    if (normal_buffer == nullptr || mSystemParameter.mForceDepth2Normal.ref()) {
        const f32 normal_scale = mSystemParameter.mNormalBufferScale.ref() > 0.0f ?
                                     mSystemParameter.mNormalBufferScale.ref() :
                                     mSystemParameter.mReflectionRenderScale.ref();
        const u32 depth_width = sead::Mathu::max(static_cast<u32>(depth->getWidth()), 1u);
        const u32 normal_width = static_cast<u32>(normal_scale * static_cast<f32>(depth_width));
        const u32 depth_height =
            sead::Mathi::max(depth->getMinHeight_(), static_cast<s32>(depth->getHeight()));
        const u32 normal_height = static_cast<u32>(normal_scale * static_cast<f32>(depth_height));

        context.mColorBufferMip5.mAllocateType = 0;
        context.mColorBufferMip5.mColorBuffer = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("lr::depth2normal_filter"),
            TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm, normal_width, normal_height, 1,
            nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

        doDepthToNormalFilter_(draw_context, static_cast<u32>(view_index), *depth);

        normal = context.mColorBufferMip5.mColorBuffer;
        own_normal_buffer = true;
        normal_mode = 0;
    }

    // The min-max chain of the depth buffer the ray march does its hierarchical traversal with.
    if (mSystemParameter.mEnableDepthMinMax.ref()) {
        const u32 depth_width = sead::Mathu::max(static_cast<u32>(depth->getWidth()), 1u);
        const u32 min_max_width = static_cast<u32>(static_cast<f32>(depth_width) * 0.5f);
        const u32 depth_height =
            sead::Mathi::max(depth->getMinHeight_(), static_cast<s32>(depth->getHeight()));
        const u32 min_max_height = static_cast<u32>(static_cast<f32>(depth_height) * 0.5f);

        context.mColorBufferMip6.mAllocateType = 0;
        context.mColorBufferMip6.mColorBuffer = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("lr::depth_min_max"),
            TextureFormat::cTextureFormat_R16_G16_uNorm, min_max_width, min_max_height,
            static_cast<u32>(mSystemParameter.mDepthMinMaxMipNum.ref()), nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

        doDepthMinMaxFilter_(draw_context, static_cast<u32>(view_index), *depth);
    }

    // The mask limits the reflection pass to the pixels that reflect. The allocator fills in the
    // depth buffer address of the mask pass through the address member of the color buffer mip;
    // GPUMemAddrBase and GPUMemVoidAddr describe the same address.
    if (mSystemParameter.mEnableMaskPass.ref()) {
        context.mColorBufferMip2.mAllocateType = 0;
        context.mColorBufferMip2.mColorBuffer = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, sead::SafeString("lr::depth_for_mask"),
            TextureFormat::cTextureFormat_Depth_16, width, height, 1,
            reinterpret_cast<GPUMemVoidAddr*>(&context.mColorBufferMip2.mDepthBufferMem),
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

        doReflectionMask_(draw_context, static_cast<u32>(view_index), *depth, *normal, mask_buffer,
                          static_cast<u32>(normal_mode));
    }

    const TextureData* pre_color = context.mpOverrideColorBuffer;
    if (pre_color == nullptr)
        pre_color = context.mColorBufferMip0.mColorBuffer;
    doReflection_(draw_context, view_index, *pre_color, *depth, *normal,
                  static_cast<u32>(normal_mode));

    if (mSystemParameter.mEnableTempFilter.ref()) {
        copyToHistoryReflectionBuffer_(draw_context, context.mColorBufferMip8.mColorBuffer,
                                       static_cast<u32>(view_index),
                                       *context.mColorBufferMip3.mColorBuffer);
    }

    doReflectionBufferBlur_(draw_context, static_cast<u32>(view_index));

    // The buffers of this frame are given back to the allocator; the history buffer is kept.
    if (mSystemParameter.mEnableReflectCache.ref())
        context.mColorBufferMip4.release();
    if (own_normal_buffer)
        context.mColorBufferMip5.release();
    if (mSystemParameter.mEnableMaskPass.ref())
        context.mColorBufferMip2.release();
    if (mSystemParameter.mEnableTempFilter.ref())
        context.mColorBufferMip7.release();
    if (mSystemParameter.mEnableDepthMinMax.ref())
        context.mColorBufferMip6.release();

    context.mRenderBuffer.setRenderTargetDepth(nullptr);
    context.mRenderBuffer.setRenderTargetColor(0, nullptr);
}

// NON_MATCHING: the calls, their arguments, the values stored and the order of the stores are
// identical. The half size of the depth buffer is kept in different registers, the temporaries of
// the texture upload occupy different stack slots and independent loads and stores are scheduled
// in a different order.
void LocalReflection::copyLinearDepthBuffer_(DrawContext* draw_context, s32 view_index,
                                             const TextureData& depth_buffer) {
    if (!mUserParameter.mEnable.ref())
        return;

    // The view index selects the context of the view; an out-of-range index falls back to the
    // context of the first view.
    Context* context_ptr = &mContexts[0];
    if (static_cast<u32>(view_index) < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    // The linear depth buffer is half the size of the depth buffer of the scene.
    const u32 depth_width = sead::Mathu::max(static_cast<u32>(depth_buffer.getWidth()), 1u);
    const u32 depth_height = static_cast<u32>(
        sead::Mathi::max(depth_buffer.getMinHeight_(), static_cast<s32>(depth_buffer.getHeight())));
    const f32 width = static_cast<f32>(depth_width);
    const f32 height = static_cast<f32>(depth_height);
    const f32 half_width = width * 0.5f;
    const f32 half_height = height * 0.5f;

    context.mColorBufferMip7.mAllocateType = 0;
    context.mColorBufferMip7.mColorBuffer = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, sead::SafeString("lr::linear_depth_reduce"), depth_buffer.getTextureFormat(),
        static_cast<u32>(half_width), static_cast<u32>(half_height), 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    context.mRenderTargetColor.applyTextureData(*context.mColorBufferMip7.mColorBuffer);
    context.mRenderTargetColor.setArraySlice(0);
    context.mRenderTargetColor.setMipLevel(0);

    context.mRenderBuffer.setRenderTargetColorNullAll();
    context.mRenderBuffer.setRenderTargetDepth(nullptr);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.setVirtualSize(sead::Vector2f(half_width, half_height));
    context.mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, half_width, half_height));
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    // The linear depth is written through the red channel only.
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setColorMask((graphics_context.getColorMask() & ~0xFu) | 1u);
    graphics_context.apply(draw_context);

    // The reduce pass has a variation for every ray jitter offset of the view.
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cLinearDepthReduceProgramIndex);
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
        program->getVariationMacros();
    program = program->getVariation(macros[0].mVariationNum);
    program->activate(draw_context, true);

    // The depth buffer is read with point filtering and without any mip mapping.
    context.mSampler0.applyTextureData(depth_buffer);
    context.mSampler0.mSamplerObject.mMagFilter = 1;
    context.mSampler0.mSamplerObject.mMinFilter = 1;
    context.mSampler0.mSamplerObject.mMipFilter = 0;
    context.mSampler0.setDirtyFlag(4);
    context.mSampler0.mSamplerObject.mLodClampMin = 0.0f;
    context.mSampler0.mSamplerObject.mLodClampMax = 0.0f;
    context.mSampler0.mSamplerObject.mLodBias = 0.0f;
    context.mSampler0.setDirtyFlag(8);
    context.mSampler0.activate(draw_context, program->getSamplerLocation(5), -1, false);

    // The jitter of the view is passed on as a fraction of the size of the depth buffer.
    UniformBlock& block = context.mFilterBlocks[6];
    block.dcbz(0);
    const sead::Vector4f jitter(context.mJitterOffset.x * 0.5f / width,
                                context.mJitterOffset.y * 0.5f / height, 0.0f, 0.0f);
    block.setData_(block.mGpuAddr, 0, &jitter, 0, 1);

    const GPUMemAddrBase flush_addr(block.mMemAddr,
                                    block.mViewStride * block.mViewIndex * block.mStride);
    flush_addr.flushCPUCache(block.mSize);

    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewStride * block.mViewIndex * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                     program->getUniformBlockLocation(0), 0, block.mSize);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));
}

// NON_MATCHING: the logic, the calls, the values and the order of the stores are identical. Only
// code generation differs: the two texture sizes, the view rectangle and the address of the
// uniform block of the pass sit in different stack slots, the values are kept in different
// registers and the depth function and the cull mode are written together instead of one after
// the other.
void LocalReflection::doDepthToNormalFilter_(DrawContext* draw_context, u32 view_index,
                                             const TextureData& depth_buffer) const {
    // The view index selects the context of the view; an out-of-range index falls back to the
    // context of the first view.
    Context* context_ptr = &mContexts[0];
    if (view_index < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    // The normal buffer of the view is the target of the filter.
    const TextureData& target = *context.mColorBufferMip5.mColorBuffer;
    const u32 target_width = sead::Mathu::max(static_cast<u32>(target.getWidth()), 1u);
    const u32 target_height =
        sead::Mathi::max(target.getMinHeight_(), static_cast<s32>(target.getHeight()));

    // The filter converts the depth buffer with the texel size of the depth buffer.
    const u32 depth_width = sead::Mathu::max(static_cast<u32>(depth_buffer.getWidth()), 1u);
    const u32 depth_height =
        sead::Mathi::max(depth_buffer.getMinHeight_(), static_cast<s32>(depth_buffer.getHeight()));
    const sead::Vector2f texel_size(1.0f / static_cast<f32>(depth_width),
                                    1.0f / static_cast<f32>(depth_height));

    // The filter has no additional parameters, but the block is declared with them.
    const sead::Vector4f filter_param(0.0f, 0.0f, 0.0f, 0.0f);
    UniformBlock& block = context.mUniformBlocks[2];
    block.dcbz(0);
    block.setData_(block.mGpuAddr, 1, &texel_size, 0, 1);
    block.setData_(block.mGpuAddr, 0, &filter_param, 0, 1);

    const GPUMemAddrBase flush_addr(block.mMemAddr,
                                    block.mViewStride * block.mViewIndex * block.mStride);
    flush_addr.flushCPUCache(block.mSize);

    // The filter renders into the normal buffer of the view.
    context.mRenderTargetColor.applyTextureData(target);
    context.mRenderTargetColor.setArraySlice(0);
    context.mRenderTargetColor.setMipLevel(0);

    context.mRenderBuffer.setRenderTargetColorNullAll();
    context.mRenderBuffer.setRenderTargetDepth(nullptr);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.setVirtualSize(
        sead::Vector2f(static_cast<f32>(target_width), static_cast<f32>(target_height)));
    context.mRenderBuffer.setPhysicalArea(sead::BoundBox2f(
        sead::Vector2f(0.0f, 0.0f),
        sead::Vector2f(static_cast<f32>(target_width), static_cast<f32>(target_height))));
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    // The normal of a pixel is reconstructed from the depth differences around it, so the pass
    // only writes the colour channels and ignores every other test.
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setStencilTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));
    graphics_context.setColorMask((graphics_context.getColorMask() & ~0xFu) | 0x7u);
    graphics_context.apply(draw_context);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cDepthFilterProgramIndex);
    program = program->getVariation(0);
    program->activate(draw_context, true);

    // The block of the view the depth buffer was rendered with.
    {
        UniformBlock& view_block = context.mUniformBlocks[0];
        const u64 addr = nvnBufferGetAddress(view_block.getBufferObj()) +
                         view_block.mViewStride * view_block.mViewIndex * view_block.mStride;
        view_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                              program->getUniformBlockLocation(0), 0, view_block.mSize);
    }

    // The block of the filter parameters.
    {
        const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                         block.mViewStride * block.mViewIndex * block.mStride;
        block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                         program->getUniformBlockLocation(1), 0, block.mSize);
    }

    // The depth buffer is read without any filtering or mip mapping.
    context.mSampler0.applyTextureData(depth_buffer);
    context.mSampler0.mSamplerObject.mMagFilter = 1;
    context.mSampler0.mSamplerObject.mMinFilter = 1;
    context.mSampler0.mSamplerObject.mMipFilter = 0;
    context.mSampler0.setDirtyFlag(4);
    context.mSampler0.mSamplerObject.mLodClampMin = 0.0f;
    context.mSampler0.mSamplerObject.mLodClampMax = 0.0f;
    context.mSampler0.mSamplerObject.mLodBias = 0.0f;
    context.mSampler0.setDirtyFlag(8);
    context.mSampler0.activate(draw_context, program->getSamplerLocation(5), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    context.mRenderTargetColor.invalidateGPUCache(draw_context);
}

// NON_MATCHING: the logic, the calls, the values and the order of the stores are identical. Only
// code generation differs: the level size, the address of the uniform block of the level and the
// bound of the loop sit in different stack slots, the float values of the previous level are
// converted at a different point of the pass and the stores of the render buffer are scheduled in
// a different order.
void LocalReflection::doDepthMinMaxFilter_(DrawContext* draw_context, u32 view_index,
                                           const TextureData& depth_buffer) const {
    // The view index selects the context of the view; an out-of-range index falls back to the
    // context of the first view.
    Context* context_ptr = &mContexts[0];
    if (view_index < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    // Every mip level of the min-max chain is the min and the max of the two by two texels of
    // the mip level above it.
    const u32 mip_num = mSystemParameter.mDepthMinMaxMipNum.ref();

    for (u32 i = 0; i < mip_num; ++i) {
        const TextureData& target = *context.mColorBufferMip6.mColorBuffer;
        const u32 level_width =
            sead::Mathi::max(static_cast<s32>(static_cast<u32>(target.getWidth()) >> i), 1);
        const u32 level_height =
            sead::Mathi::max(target.getMinHeight_(), static_cast<s32>(target.getHeight()) >> i);
        const sead::Vector2f texel_size(1.0f / static_cast<f32>(level_width),
                                        1.0f / static_cast<f32>(level_height));

        // The min and the max are scaled by the parameters of the reduce filter.
        const sead::Vector4f filter_param(mSystemParameter.mFilterParam0.ref(),
                                          mSystemParameter.mFilterParam1.ref(),
                                          mSystemParameter.mFilterParam2.ref(), 0.0f);
        UniformBlock& block = context.mDepthBlocks[i];
        block.dcbz(0);
        block.setData_(block.mGpuAddr, 1, &texel_size, 0, 1);
        block.setData_(block.mGpuAddr, 0, &filter_param, 0, 1);

        const GPUMemAddrBase flush_addr(block.mMemAddr,
                                        block.mViewStride * block.mViewIndex * block.mStride);
        flush_addr.flushCPUCache(block.mSize);

        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderTargetColor.applyTextureData(target);
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);

        // The depth buffer itself is the input of the first level; the passes after it read the
        // level above them from the min-max chain.
        if (i == 0) {
            context.mSampler0.applyTextureData(depth_buffer);
            context.mSampler0.mSamplerObject.mLodClampMin = 0.0f;
            context.mSampler0.mSamplerObject.mLodClampMax = 0.0f;
            context.mSampler0.mSamplerObject.mLodBias = 0.0f;
            context.mSampler0.setDirtyFlag(8);
        } else {
            context.mSampler0.applyTextureData(target);
            const f32 lod = static_cast<f32>(i - 1);
            context.mSampler0.mSamplerObject.mLodClampMin = lod;
            context.mSampler0.mSamplerObject.mLodClampMax = lod;
            context.mSampler0.mSamplerObject.mLodBias = 0.0f;
            context.mSampler0.setDirtyFlag(8);
        }

        if (mSystemParameter.mDepthFilterLinear.ref()) {
            context.mSampler0.mSamplerObject.mMagFilter = 1;
            context.mSampler0.mSamplerObject.mMinFilter = 1;
            context.mSampler0.mSamplerObject.mMipFilter = 0;
            context.mSampler0.setDirtyFlag(4);
        } else {
            context.mSampler0.mSamplerObject.mMagFilter = 0;
            context.mSampler0.mSamplerObject.mMinFilter = 0;
            context.mSampler0.mSamplerObject.mMipFilter = 0;
            context.mSampler0.setDirtyFlag(4);
        }

        context.mRenderTargetColor.setArraySlice(0);
        context.mRenderTargetColor.setMipLevel(i);

        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(static_cast<f32>(level_width), static_cast<f32>(level_height)));
        context.mRenderBuffer.setPhysicalArea(sead::BoundBox2f(
            sead::Vector2f(0.0f, 0.0f),
            sead::Vector2f(static_cast<f32>(level_width), static_cast<f32>(level_height))));
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);

        // Only the red and the green channel store a value: the min and the max of the depth.
        sead::GraphicsContext graphics_context;
        graphics_context.setDepthFunc(
            static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setAlphaTestEnable(false);
        graphics_context.setStencilTestEnable(false);
        graphics_context.setBlendEnable(0, false);
        graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));
        graphics_context.setColorMask((graphics_context.getColorMask() & ~0xFu) | 0x3u);
        graphics_context.apply(draw_context);

        // The reduce filter has a variation for a linear and for a non-linear depth buffer.
        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(cDepthFilterProgramIndex);
        const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
            program->getVariationMacros();
        program = program->getVariation(macros[0].mVariationNum * 2);
        program->activate(draw_context, true);

        // The block of the view the depth buffer was rendered with.
        {
            UniformBlock& view_block = context.mUniformBlocks[0];
            const u64 addr = nvnBufferGetAddress(view_block.getBufferObj()) +
                             view_block.mViewStride * view_block.mViewIndex * view_block.mStride;
            view_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                                  program->getUniformBlockLocation(0), 0, view_block.mSize);
        }

        // The block of the level that is drawn.
        {
            const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                             block.mViewStride * block.mViewIndex * block.mStride;
            block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                             program->getUniformBlockLocation(1), 0, block.mSize);
        }

        context.mSampler0.activate(draw_context, program->getSamplerLocation(5), -1, false);
        utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));

        context.mRenderTargetColor.invalidateGPUCache(draw_context);
    }
}

// NON_MATCHING: the logic, the calls, the values and the order of the stores are identical. Only
// code generation differs: the size of the target, the context and the render targets are kept in
// different registers and stack slots and the independent stores of the render buffer, of the
// hierarchical Z buffer and of the dirty flags are scheduled in a different order.
void LocalReflection::doReflectionMask_(DrawContext* draw_context, u32 view_index,
                                        const TextureData& depth_buffer,
                                        const TextureData& normal_buffer,
                                        const TextureData* mask_buffer, u32 normal_mode) const {
    // The view index selects the context of the view; an out-of-range index falls back to the
    // context of the first view.
    Context* context_ptr = &mContexts[0];
    if (view_index < static_cast<u32>(mContexts.size()))
        context_ptr = &mContexts[view_index];
    Context& context = *context_ptr;

    // The mask is drawn into the reflection cache while one is kept and into the reflection
    // buffer the renderer samples otherwise.
    const TextureData& target =
        *(mSystemParameter.mEnableReflectCache.ref() ? context.mColorBufferMip4.mColorBuffer :
                                                       context.mColorBufferMip3.mColorBuffer);

    context.mRenderTargetColor.applyTextureData(target);
    context.mRenderTargetColor.setArraySlice(0);
    context.mRenderTargetColor.setMipLevel(0);

    const u32 width = sead::Mathu::max(static_cast<u32>(target.getWidth()), 1u);
    const u32 height =
        sead::Mathi::max(target.getMinHeight_(), static_cast<s32>(target.getHeight()));

    // The depth the mask is tested against is rendered into a depth only buffer of the view.
    context.mRenderTargetDepth.applyTextureData(*context.mColorBufferMip2.mColorBuffer);
    context.mRenderTargetDepth.setArraySlice(0);
    context.mRenderTargetDepth.setMipLevel(0);

    // The hierarchical Z buffer of the mask pass is the depth buffer that was allocated with the
    // mask target; it is only used when it is enabled.
    const GPUMemAddrBase hi_z_addr = mSystemParameter.mEnableHiZ.ref() ?
                                         context.mColorBufferMip2.mDepthBufferMem :
                                         GPUMemAddrBase();
    context.mRenderTargetDepth.setHiZBuffer(hi_z_addr);

    context.mRenderBuffer.setRenderTargetColorNullAll();
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.setRenderTargetDepth(&context.mRenderTargetDepth);
    context.mRenderBuffer.setVirtualSize(
        sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));
    context.mRenderBuffer.setPhysicalArea(
        sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f),
                         sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height))));
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
    graphics_context.setDepthTestEnable(true);
    graphics_context.setDepthWriteEnable(true);
    graphics_context.setAlphaTestEnable(false);
    graphics_context.setStencilTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));

    // The mask pass fills the depth buffer the reflection pass is tested against. The colour of
    // the target is only cleared while the reflection cache needs a defined background.
    if (mSystemParameter.mEnableReflectCache.ref()) {
        graphics_context.setColorMask((graphics_context.getColorMask() & ~0xFu) | 0x7u);
        graphics_context.apply(draw_context);
        context.mRenderBuffer.clear(draw_context, 0,
                                    sead::FrameBuffer::cColor | sead::FrameBuffer::cDepth,
                                    sead::Color4f::cBlack, 1.0f, 0);
    } else {
        graphics_context.setColorMask(graphics_context.getColorMask() & ~0xFu);
        graphics_context.apply(draw_context);
        context.mRenderBuffer.clear(draw_context, 0, sead::FrameBuffer::cDepth,
                                    sead::Color4f::cBlack, 1.0f, 0);
    }

    // The roughness mask of the game is only available when the game rendered one and the
    // roughness test is enabled.
    const bool use_roughness = mask_buffer != nullptr && mSystemParameter.mEnableRoughness.ref();

    // The mask pass has a variation per normal mode and for each of the optional inputs.
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cReflectionMaskProgramIndex);
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
        program->getVariationMacros();
    const s32 variation_index =
        (use_roughness ? macros[1].mVariationNum : 0) +
        macros[0].mVariationNum * static_cast<s32>(normal_mode) +
        (mSystemParameter.mEnableDepthMinMax.ref() ? macros[2].mVariationNum : 0);
    program = program->getVariation(variation_index);
    program->activate(draw_context, true);

    // The normal of the scene is read as it is.
    context.mSampler0.applyTextureData(normal_buffer);
    context.mSampler0.mSamplerObject.mMagFilter = 1;
    context.mSampler0.mSamplerObject.mMinFilter = 1;
    context.mSampler0.mSamplerObject.mMipFilter = 0;
    context.mSampler0.setDirtyFlag(4);
    context.mSampler0.mSamplerObject.mLodClampMin = 0.0f;
    context.mSampler0.mSamplerObject.mLodClampMax = 0.0f;
    context.mSampler0.mSamplerObject.mLodBias = 0.0f;
    context.mSampler0.setDirtyFlag(8);
    context.mSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);

    // The depth buffer is sampled outside of its area as white, so a pixel that marches out of
    // the scene reflects.
    context.mSampler1.applyTextureData(depth_buffer);
    context.mSampler1.mSamplerObject.mLodClampMin = 0.0f;
    context.mSampler1.mSamplerObject.mLodClampMax = 0.0f;
    context.mSampler1.mSamplerObject.mLodBias = 0.0f;
    context.mSampler1.setDirtyFlag(8);
    if (mSystemParameter.mUseDepthLinearFilter.ref()) {
        context.mSampler1.mSamplerObject.mMagFilter = 1;
        context.mSampler1.mSamplerObject.mMinFilter = 1;
        context.mSampler1.mSamplerObject.mMipFilter = 0;
        context.mSampler1.setDirtyFlag(4);
    } else {
        context.mSampler1.mSamplerObject.mMagFilter = 0;
        context.mSampler1.mSamplerObject.mMinFilter = 0;
        context.mSampler1.mSamplerObject.mMipFilter = 0;
        context.mSampler1.setDirtyFlag(4);
    }
    context.mSampler1.mSamplerObject.mWrapModeS = 5;
    context.mSampler1.mSamplerObject.mWrapModeT = 5;
    context.mSampler1.mSamplerObject.mWrapModeR = 5;
    context.mSampler1.setDirtyFlag(2);
    context.mSampler1.mSamplerObject.mBorderColor[0] = 1.0f;
    context.mSampler1.mSamplerObject.mBorderColor[1] = 1.0f;
    context.mSampler1.mSamplerObject.mBorderColor[2] = 1.0f;
    context.mSampler1.mSamplerObject.mBorderColor[3] = 1.0f;
    context.mSampler1.setDirtyFlag(0x20);
    context.mSampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);

    // The ray march of the reflection climbs down the min-max chain of the depth buffer.
    if (mSystemParameter.mEnableDepthMinMax.ref()) {
        context.mSampler2.applyTextureData(*context.mColorBufferMip6.mColorBuffer);
        const f32 mip_num = static_cast<f32>(mSystemParameter.mDepthMinMaxMipNum.ref());
        context.mSampler2.mSamplerObject.mLodClampMin = mip_num;
        context.mSampler2.mSamplerObject.mLodClampMax = mip_num;
        context.mSampler2.mSamplerObject.mLodBias = 0.0f;
        context.mSampler2.setDirtyFlag(8);
        context.mSampler2.mSamplerObject.mMagFilter = 1;
        context.mSampler2.mSamplerObject.mMinFilter = 1;
        context.mSampler2.mSamplerObject.mMipFilter = 0;
        context.mSampler2.setDirtyFlag(4);
        context.mSampler2.mSamplerObject.mWrapModeS = 5;
        context.mSampler2.mSamplerObject.mWrapModeT = 5;
        context.mSampler2.mSamplerObject.mWrapModeR = 5;
        context.mSampler2.setDirtyFlag(2);
        context.mSampler2.mSamplerObject.mBorderColor[0] = 1.0f;
        context.mSampler2.mSamplerObject.mBorderColor[1] = 1.0f;
        context.mSampler2.mSamplerObject.mBorderColor[2] = 1.0f;
        context.mSampler2.mSamplerObject.mBorderColor[3] = 1.0f;
        context.mSampler2.setDirtyFlag(0x20);
        context.mSampler2.activate(draw_context, program->getSamplerLocation(8), -1, false);
    }

    // The roughness mask of the scene limits the reflection to the pixels that reflect.
    if (use_roughness) {
        context.mSampler3.applyTextureData(*mask_buffer);
        context.mSampler3.mSamplerObject.mLodClampMin = 0.0f;
        context.mSampler3.mSamplerObject.mLodClampMax = 0.0f;
        context.mSampler3.mSamplerObject.mLodBias = 0.0f;
        context.mSampler3.setDirtyFlag(8);
        context.mSampler3.mSamplerObject.mMagFilter = 1;
        context.mSampler3.mSamplerObject.mMinFilter = 1;
        context.mSampler3.mSamplerObject.mMipFilter = 0;
        context.mSampler3.setDirtyFlag(4);
        context.mSampler3.mSamplerObject.mWrapModeS = 5;
        context.mSampler3.mSamplerObject.mWrapModeT = 5;
        context.mSampler3.mSamplerObject.mWrapModeR = 5;
        context.mSampler3.setDirtyFlag(2);
        context.mSampler3.mSamplerObject.mBorderColor[0] = 1.0f;
        context.mSampler3.mSamplerObject.mBorderColor[1] = 1.0f;
        context.mSampler3.mSamplerObject.mBorderColor[2] = 1.0f;
        context.mSampler3.mSamplerObject.mBorderColor[3] = 1.0f;
        context.mSampler3.setDirtyFlag(0x20);
        context.mSampler3.activate(draw_context, program->getSamplerLocation(2), -1, false);
    }

    // The block of the view the reflection is rendered for.
    {
        UniformBlock& view_block = context.mUniformBlocks[0];
        const u64 addr = nvnBufferGetAddress(view_block.getBufferObj()) +
                         view_block.mViewStride * view_block.mViewIndex * view_block.mStride;
        view_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                              program->getUniformBlockLocation(0), 0, view_block.mSize);
    }

    // The block of the depth threshold the mask test of the reflection starts from.
    {
        UniformBlock& depth_block = context.mUniformBlocks[4];
        const u64 addr = nvnBufferGetAddress(depth_block.getBufferObj()) +
                         depth_block.mViewStride * depth_block.mViewIndex * depth_block.mStride;
        depth_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                               program->getUniformBlockLocation(2), 0, depth_block.mSize);
    }

    // The block of the plane the reflection is mirrored across.
    {
        UniformBlock& reflection_block = context.mUniformBlocks[1];
        const u64 addr =
            nvnBufferGetAddress(reflection_block.getBufferObj()) +
            reflection_block.mViewStride * reflection_block.mViewIndex * reflection_block.mStride;
        reflection_block.setUniform(draw_context, reinterpret_cast<u64>(&addr),
                                    program->getUniformBlockLocation(1), 0, reflection_block.mSize);
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    context.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    context.mRenderBuffer.getRenderTargetDepth()->invalidateGPUCache(draw_context);
}

}  // namespace agl::lght
