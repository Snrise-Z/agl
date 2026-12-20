#include "KingSystem/Graphics/aglShadowMap.h"

#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::sdw {

// NON_MATCHING: the same parameters are declared with the same names, labels, metas and default
// values and the same members are constructed in the same order; the function has the exact
// original size, only the instruction scheduling of the vtable stores, the parameter construction
// and the member initialisation differs.
ShadowMap::ShadowMap()
    : mType(0, "shadow_map_type", "Shadow Map Type", "", this),
      mSizeW(512, "size_w", "幅", "Min=32,Max=2048", this),
      mSizeH(512, "size_h", "高さ", "Min=32,Max=2048", this),
      mReduceType(0, "reduce_type", "縮小バッファ生成タイプ", "", this),
      mEnableHiZ(false, "enable_hiz", "HiZ有効", "", this),
      mForceArray(false, "force_array", "１枚でもArray", "", this),
      mUse16Unorm(false, "use_16_unorm", "16_UNorm", "", this),
      mAllocWithoutContext(false, "alloc_without_ctx", "WithoutContext", "", this),
      mAllocFromMem1(true, "alloc_from_mem1", "Mem1", "", this),
      mExpandToMem2(false, "expand_to_mem2", "Expand To Mem2", "", this),
      mExpandAllSlice(true, "expand_all_slice", "全SliceをまとめてExpand", "", this),
      mScissor(true, "scissor", "Scissor", "", this),
      mCreateHalf(false, "create_half", "縮小バッファ生成（Half）", "", this),
      mHalfSizeCascadeNum(-1, "half_size_cascade_num", "縮小バッファカスケード数（Half）",
                          "Min=-1,Max=4", this),
      mCreateQuarter(false, "create_quarter", "縮小バッファ生成（Quarter）", "", this),
      mQuarterSizeCascadeNum(-1, "quater_size_cascade_num", "縮小バッファカスケード数（Quat）",
                             "Min=-1,Max=4", this),
      mReduceMem1(true, "reduce_mem1", "縮小バッファをMem1に生成", "", this),
      mScissorMargin(1.0f, "scissor_margin", "Scissor Margin", "Min=0,Max=4", this) {}

ShadowMap::~ShadowMap() {
    free();
    mDebugTexturePage.cleanUp();
}

void ShadowMap::free() {
    if (mDepthBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mDepthBuffer);
        mDepthBuffer = nullptr;
    }
    if (mVsmBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mVsmBuffer);
        mVsmBuffer = nullptr;
    }
    if (mExpandBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mExpandBuffer);
        mExpandBuffer = nullptr;
    }
    if (mReduceBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mReduceBuffer);
        mReduceBuffer = nullptr;
    }
    if (mHalfBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mHalfBuffer);
        mHalfBuffer = nullptr;
    }
}

void ShadowMap::freeFullOnly() {
    if (mDepthBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mDepthBuffer);
        mDepthBuffer = nullptr;
    }
    if (mVsmBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mVsmBuffer);
        mVsmBuffer = nullptr;
    }
    if (mExpandBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mExpandBuffer);
        mExpandBuffer = nullptr;
    }
}

void ShadowMap::freeHalf() const {
    if (mHalfBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mHalfBuffer);
        mHalfBuffer = nullptr;
    }
}

// NON_MATCHING: the same sampler state, sampler defaults and debug texture page are set up in the
// same order; the compiler materialises the constant border colour with a 64-bit immediate instead
// of loading it from read-only data and schedules the atomic dirty-flag updates slightly
// differently.
void ShadowMap::initialize(const CreateArg&, sead::Heap* heap) {
    // The depth, half and reduced resolution samplers all sample a clamped depth texture with a
    // constant border and comparison state.
    mDepthSampler.mSamplerObject.mWrapModeS = 5;
    mDepthSampler.mSamplerObject.mWrapModeT = 5;
    mDepthSampler.mSamplerObject.mWrapModeR = 7;
    mDepthSampler.setDirtyFlag(2);
    mDepthSampler.mSamplerObject.mBorderColor[0] = 1.0f;
    mDepthSampler.mSamplerObject.mBorderColor[1] = 1.0f;
    mDepthSampler.mSamplerObject.mBorderColor[2] = 1.0f;
    mDepthSampler.mSamplerObject.mBorderColor[3] = 1.0f;
    mDepthSampler.setDirtyFlag(0x20);
    mDepthSampler.markCompareDirty();
    mDepthSampler.setDirtyFlag(0x10);
    mDepthSampler.mSamplerObject.mCompareFunc = 4;
    mDepthSampler.markCompareDirty();
    mDepthSampler.setDirtyFlag(0x10);

    mHalfSampler.mSamplerObject.mWrapModeS = 5;
    mHalfSampler.mSamplerObject.mWrapModeT = 5;
    mHalfSampler.mSamplerObject.mWrapModeR = 7;
    mHalfSampler.setDirtyFlag(2);
    mHalfSampler.mSamplerObject.mBorderColor[0] = 1.0f;
    mHalfSampler.mSamplerObject.mBorderColor[1] = 1.0f;
    mHalfSampler.mSamplerObject.mBorderColor[2] = 1.0f;
    mHalfSampler.mSamplerObject.mBorderColor[3] = 1.0f;
    mHalfSampler.setDirtyFlag(0x20);
    mHalfSampler.markCompareDirty();
    mHalfSampler.setDirtyFlag(0x10);
    mHalfSampler.mSamplerObject.mCompareFunc = 4;
    mHalfSampler.markCompareDirty();
    mHalfSampler.setDirtyFlag(0x10);

    mReduceSampler.mSamplerObject.mWrapModeS = 5;
    mReduceSampler.mSamplerObject.mWrapModeT = 5;
    mReduceSampler.mSamplerObject.mWrapModeR = 7;
    mReduceSampler.setDirtyFlag(2);
    mReduceSampler.mSamplerObject.mBorderColor[0] = 1.0f;
    mReduceSampler.mSamplerObject.mBorderColor[1] = 1.0f;
    mReduceSampler.mSamplerObject.mBorderColor[2] = 1.0f;
    mReduceSampler.mSamplerObject.mBorderColor[3] = 1.0f;
    mReduceSampler.setDirtyFlag(0x20);
    mReduceSampler.markCompareDirty();
    mReduceSampler.setDirtyFlag(0x10);
    mReduceSampler.mSamplerObject.mCompareFunc = 4;
    mReduceSampler.markCompareDirty();
    mReduceSampler.setDirtyFlag(0x10);

    mpCurrentSampler = &mDepthSampler;
    mDebugTexturePage.setUp(1, "Shadow Map", heap);
}

// NON_MATCHING: the same texture allocations, format and allocate-type selection, HiZ setup,
// texture applications and sampler updates happen in the same order; only the register allocation
// and instruction scheduling differ.
void ShadowMap::allocDepthBuffer(DrawContext* draw_context, s32 cascade_num, s32 mip_level) {
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    const TextureFormat depth_format = mUse16Unorm.ref() ? TextureFormat::cTextureFormat_Depth_16 :
                                                           TextureFormat::cTextureFormat_Depth_32;
    const TextureFormat expand_format = mUse16Unorm.ref() ?
                                            TextureFormat::cTextureFormat_R16_uNorm :
                                            TextureFormat::cTextureFormat_R32_float;
    const auto depth_allocate_type =
        static_cast<utl::DynamicTextureAllocator::AllocateType>(mAllocFromMem1.ref() ? 0 : 1);
    GPUMemVoidAddr hiz_addr = {};

    TextureData* buffer;
    if (cascade_num == 1 && !mForceArray.ref()) {
        if (mAllocWithoutContext.ref()) {
            buffer = allocator->allocWithoutContext(draw_context, "shadow_map_depth", depth_format,
                                                    mSizeW.ref(), mSizeH.ref(), mip_level,
                                                    mEnableHiZ.ref() ? &hiz_addr : nullptr,
                                                    depth_allocate_type, true, false);
        } else {
            buffer =
                allocator->alloc(draw_context, "shadow_map_depth", depth_format, mSizeW.ref(),
                                 mSizeH.ref(), mip_level, mEnableHiZ.ref() ? &hiz_addr : nullptr,
                                 depth_allocate_type, true, false);
        }
        mDepthBuffer = buffer;

        if (mExpandToMem2.ref() && mEnableHiZ.ref()) {
            if (mAllocWithoutContext.ref()) {
                buffer = allocator->allocWithoutContext(
                    draw_context, "shadow_map_expand_mem2", expand_format, mSizeW.ref(),
                    mSizeH.ref(), mip_level, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true, false);
            } else {
                buffer = allocator->alloc(
                    draw_context, "shadow_map_expand_mem2", expand_format, mSizeW.ref(),
                    mSizeH.ref(), mip_level, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true, false);
            }
            mExpandBuffer = buffer;
        }
    } else {
        if (mAllocWithoutContext.ref()) {
            buffer = allocator->allocArrayWithoutContext(
                draw_context, "shadow_map_depth", depth_format, mSizeW.ref(), mSizeH.ref(),
                cascade_num, mip_level, mEnableHiZ.ref() ? &hiz_addr : nullptr, depth_allocate_type,
                true, false);
        } else {
            buffer = allocator->allocArray(draw_context, "shadow_map_depth", depth_format,
                                           mSizeW.ref(), mSizeH.ref(), cascade_num, mip_level,
                                           mEnableHiZ.ref() ? &hiz_addr : nullptr,
                                           depth_allocate_type, true, false);
        }
        mDepthBuffer = buffer;

        if (mExpandToMem2.ref() && mEnableHiZ.ref()) {
            if (mAllocWithoutContext.ref()) {
                buffer = allocator->allocArrayWithoutContext(
                    draw_context, "shadow_map_expand_mwm2", expand_format, mSizeW.ref(),
                    mSizeH.ref(), cascade_num, mip_level, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true, false);
            } else {
                buffer = allocator->allocArray(
                    draw_context, "shadow_map_expand_mem2", expand_format, mSizeW.ref(),
                    mSizeH.ref(), cascade_num, mip_level, nullptr,
                    static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true, false);
            }
            mExpandBuffer = buffer;
        }
    }

    mDepthBufferWithoutContext = mAllocWithoutContext.ref();

    mDepthTarget.applyTextureData(*mDepthBuffer, 0, 0);
    mDepthTarget.setHiZBuffer(mEnableHiZ.ref() ? hiz_addr : GPUMemVoidAddr());

    if (mExpandToMem2.ref() && mEnableHiZ.ref())
        mDepthSampler.applyTextureData(*mExpandBuffer);
    else
        mDepthSampler.applyTextureData(*mDepthBuffer);
}

// NON_MATCHING: identical logic and calls in the same order; the compiler keeps the intermediate
// scissor values and the render buffer size in a different set of registers, which changes the
// stack frame and the schedule of the size computation.
void ShadowMap::beginDepthBuffer(DrawContext* draw_context, s32 cascade_index,
                                 const sead::Vector2f& offset, const sead::Vector2f& size) {
    const s32 min_slice = mDepthTarget.getMinSlice_();
    if (mDepthBufferDirty) {
        const s32 slice_num =
            sead::Mathi::max(min_slice, static_cast<s32>(mDepthTarget.getDepth()));
        const s32 mip_level = mDepthTarget.getMipLevelNum();
        free();
        allocDepthBuffer(draw_context, slice_num, mip_level);
        mDepthBufferDirty = false;
    }

    mDepthTarget.setArraySlice(cascade_index);

    mRenderBuffer.setRenderTargetColorNullAll();
    mRenderBuffer.setRenderTargetDepth(&mDepthTarget);
    mRenderBuffer.setVirtualSize(
        sead::Vector2f(static_cast<f32>(mSizeW.ref()), static_cast<f32>(mSizeH.ref())));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, static_cast<f32>(mSizeW.ref()),
                                                   static_cast<f32>(mSizeH.ref())));
    mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);
    mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cDepth,
                            sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f), 1.0f, 0,
                            sead::Viewport(mRenderBuffer), true);

    if (mScissor.ref()) {
        const f32 margin = mScissorMargin.ref();
        const f32 left = sead::Mathf::clampMin(
            static_cast<f32>(sead::Mathf::floor(offset.x * mSizeW.ref() - margin)), 0.0f);
        const f32 top = sead::Mathf::clampMin(
            static_cast<f32>(sead::Mathf::floor(offset.y * mSizeH.ref() - margin)), 0.0f);
        const f32 width = sead::Mathf::clampMax(
            static_cast<f32>(sead::Mathf::ceil(size.x * mSizeW.ref() + margin * 2.0f)),
            static_cast<f32>(mSizeW.ref()));
        const f32 height = sead::Mathf::clampMax(
            static_cast<f32>(sead::Mathf::ceil(size.y * mSizeH.ref() + margin * 2.0f)),
            static_cast<f32>(mSizeH.ref()));
        sead::Viewport scissor_viewport(left, top, width, height);
        scissor_viewport.applyScissor(draw_context, mRenderBuffer);
    }
}

}  // namespace agl::sdw
