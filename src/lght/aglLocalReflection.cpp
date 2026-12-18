#include "lght/aglLocalReflection.h"

#include <new>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <prim/seadSafeString.h>
#include <random/seadGlobalRandom.h>

#include "common/aglDrawContext.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglGraphicsContextFields.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglTextureDataInitializerRAW.h"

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
        GraphicsContextFields& fields =
            *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
        // The clear only writes the colour channels: the depth, stencil and alpha tests, the
        // blending and the face culling are turned off.
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        fields.mAlphaTestEnable = false;
        fields.mStencilTestEnable = false;
        graphics_context.setBlendEnable(0, false);
        fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK);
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
            GraphicsContextFields& fields =
                *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
            graphics_context.setDepthTestEnable(false);
            graphics_context.setDepthWriteEnable(false);
            fields.mAlphaTestEnable = false;
            fields.mStencilTestEnable = false;
            graphics_context.setBlendEnable(0, false);
            fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK);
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

}  // namespace agl::lght
