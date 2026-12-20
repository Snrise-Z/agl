#include "KingSystem/Graphics/aglShadowMap.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadBoundBox.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureFormatInfo.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDevTools.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::sdw {

namespace {

/// The shader program the variance shadow map draws with. Its variations hold the two texture
/// layouts and the three passes at variation 2 * pass + is_array.
constexpr s32 cVsmProgramIndex = 105;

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

void ShadowMap::endDepthBuffer(DrawContext* draw_context, s32 cascade_index) {
    // The HiZ buffer is expanded as each cascade ends unless the whole array is expanded at once or
    // the expanded buffer lives in mem2.
    if (!mExpandAllSlice.ref() && mEnableHiZ.ref() && !mExpandToMem2.ref())
        mDepthTarget.expandHiZBuffer(draw_context);

    mDepthTarget.invalidateGPUCache(draw_context);

    // The HiZ buffer of the whole array is only expanded once the last cascade is done.
    const s32 last_slice =
        sead::Mathi::max(mDepthSampler.getTextureData().getMinSlice_(),
                         static_cast<s32>(mDepthSampler.getTextureData().getDepth())) -
        1;
    if (cascade_index != last_slice)
        return;

    if (mExpandAllSlice.ref()) {
        if (mEnableHiZ.ref()) {
            // When the HiZ buffer lives in mem2 the depth sampler reads the expanded buffer, so the
            // depth buffer and the buffers of the reduce levels are released here.
            if (mExpandToMem2.ref()) {
                if (mDepthBuffer != nullptr) {
                    utl::DynamicTextureAllocator::instance()->free(mDepthBuffer);
                    mDepthBuffer = nullptr;
                }
                if (mReduceBuffer != nullptr) {
                    utl::DynamicTextureAllocator::instance()->free(mReduceBuffer);
                    mReduceBuffer = nullptr;
                }
                if (mHalfBuffer != nullptr) {
                    utl::DynamicTextureAllocator::instance()->free(mHalfBuffer);
                    mHalfBuffer = nullptr;
                }
            } else if (cascade_index == 0) {
                mDepthTarget.expandHiZBuffer(draw_context);
            } else {
                mDepthTarget.expandHiZBufferAllSlice(draw_context);
            }
        }
    } else if (mExpandToMem2.ref() && mEnableHiZ.ref()) {
        // When the HiZ buffer lives in mem2 the depth sampler reads the expanded buffer, so the
        // depth buffer and the buffers of the reduce levels are released here.
        if (mDepthBuffer != nullptr) {
            utl::DynamicTextureAllocator::instance()->free(mDepthBuffer);
            mDepthBuffer = nullptr;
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

    mpCurrentSampler = &mDepthSampler;
}

// NON_MATCHING: the same formats, graphics state, texture allocations, render target applications,
// draws and sampler updates are performed in the same order with the same values; only the register
// allocation and the spill slots of the loop counter and of the reduced size differ, which also
// changes the pairing of two of the stack loads and stores.
void ShadowMap::drawReduce(DrawContext* draw_context) const {
    if (!mCreateHalf.ref() && !mCreateQuarter.ref())
        return;

    // The reduced shadow map holds color values, so the depth format of the depth buffer is
    // replaced by the color format of the same size.
    TextureFormat format =
        static_cast<TextureFormat>(mDepthSampler.getTextureData().getTextureFormat());
    if (format == TextureFormat::cTextureFormat_Depth_32)
        format = TextureFormat::cTextureFormat_R32_float;
    else if (format == TextureFormat::cTextureFormat_Depth_16)
        format = TextureFormat::cTextureFormat_R16_uNorm;

    // A depth format the GPU can render into is reduced through the depth target, any other
    // format through the color target.
    const bool is_depth_target = TextureFormatInfo::isUsableAsRenderTargetDepth(format);
    const auto allocate_type =
        static_cast<utl::DynamicTextureAllocator::AllocateType>(mReduceMem1.ref() ? 0 : 1);
    // An array depth buffer is reduced slice by slice, a single one in a single pass. The agl
    // texture type of an array texture is the NVN texture target, which is cTextureType_1D_Array
    // for a 2D array.
    const bool is_array =
        mDepthSampler.getTextureData().getTextureType() == TextureType::cTextureType_1D_Array;

    if (is_depth_target) {
        sead::GraphicsContext graphics_context;
        graphics_context.setColorMask(graphics_context.getColorMask() & ~0xF);
        graphics_context.setDepthTestEnable(true);
        graphics_context.setDepthWriteEnable(true);
        graphics_context.setDepthFunc(
            static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
        graphics_context.setBlendEnable(0, false);
        graphics_context.apply(draw_context);

        mRenderBuffer.setRenderTargetColorNullAll();
        mRenderBuffer.setRenderTargetDepth(&mReduceTarget);
    } else {
        sead::GraphicsContext graphics_context;
        graphics_context.setColorMask((graphics_context.getColorMask() & ~0xF) | 0x1);
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setBlendEnable(0, false);
        graphics_context.apply(draw_context);

        mRenderBuffer.setRenderTargetColor(0, &mColorTarget);
        mRenderBuffer.setRenderTargetDepth(nullptr);
    }

    // The reduce pass reads the depth buffer without writing to it, and the minimum/maximum
    // reduce reads the samples point wise while the other reduce types average them.
    mTempSampler.applyTextureData(mDepthSampler.getTextureData());
    if (mReduceType.ref() == 3) {
        mTempSampler.mSamplerObject.mMagFilter = 0;
        mTempSampler.mSamplerObject.mMinFilter = 0;
        mTempSampler.mSamplerObject.mMipFilter = 0;
        mTempSampler.setDirtyFlag(4);
    } else {
        mTempSampler.mSamplerObject.mMagFilter = 1;
        mTempSampler.mSamplerObject.mMinFilter = 1;
        mTempSampler.mSamplerObject.mMipFilter = 0;
        mTempSampler.setDirtyFlag(4);
    }

    // Level 0 is the half resolution map, level 1 the quarter resolution map.
    s32 width = mSizeW.ref();
    s32 height = mSizeH.ref();
    for (s32 i = 0; i < 2; i++) {
        width /= 2;
        height /= 2;

        const f32 reduced_w = static_cast<f32>(width);
        const f32 reduced_h = static_cast<f32>(height);
        mRenderBuffer.setVirtualSize(sead::Vector2f(reduced_w, reduced_h));
        mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, reduced_w, reduced_h));
        sead::Viewport viewport(mRenderBuffer);
        viewport.apply(draw_context, mRenderBuffer);

        // The cascade count parameter of the level can lower the number of slices, which never
        // exceeds the number of slices of the depth buffer.
        s32 slice_num =
            sead::Mathi::max(mDepthSampler.getTextureData().getMinSlice_(),
                             static_cast<s32>(mDepthSampler.getTextureData().getDepth()));
        if (i == 0) {
            if (mHalfSizeCascadeNum.ref() != -1)
                slice_num = mHalfSizeCascadeNum.ref();
        } else if (i == 1) {
            if (mQuarterSizeCascadeNum.ref() != -1)
                slice_num = mQuarterSizeCascadeNum.ref();
        }
        slice_num = sead::Mathi::min(
            slice_num,
            sead::Mathi::max(mDepthSampler.getTextureData().getMinSlice_(),
                             static_cast<s32>(mDepthSampler.getTextureData().getDepth())));

        utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

        TextureData* buffer;
        if (is_array) {
            if (mAllocWithoutContext.ref()) {
                buffer = allocator->allocArrayWithoutContext(
                    draw_context, "shadow_map_reduce_depth", format, width, height, slice_num, 1,
                    nullptr, allocate_type, true, false);
            } else {
                buffer = allocator->allocArray(draw_context, "shadow_map_reduce_depth", format,
                                               width, height, slice_num, 1, nullptr, allocate_type,
                                               true, false);
            }
        } else {
            if (mAllocWithoutContext.ref()) {
                buffer = allocator->allocWithoutContext(draw_context, "shadow_map_reduce_depth",
                                                        format, width, height, 1, nullptr,
                                                        allocate_type, true, false);
            } else {
                buffer = allocator->alloc(draw_context, "shadow_map_reduce_depth", format, width,
                                          height, 1, nullptr, allocate_type, true, false);
            }
        }

        if (is_array) {
            for (s32 slice = 0; slice < slice_num; slice++) {
                if (is_depth_target)
                    mReduceTarget.applyTextureData(*buffer, 0, slice);
                else
                    mColorTarget.applyTextureData(*buffer, 0, slice);

                mRenderBuffer.bind(draw_context);

                switch (mReduceType.ref()) {
                case 1:
                    utl::ImageFilter2D::draw2DArrayMinMaxQuadTriangle(draw_context, mTempSampler,
                                                                      true, is_depth_target, slice);
                    break;
                case 0:
                    utl::ImageFilter2D::draw2DArrayMinMaxQuadTriangle(
                        draw_context, mTempSampler, false, is_depth_target, slice);
                    break;
                case 2:
                case 3:
                    if (is_depth_target) {
                        utl::ImageFilter2D::draw2DArrayDepthQuadTriangle(draw_context, mTempSampler,
                                                                         slice);
                    } else {
                        utl::ImageFilter2D::draw2DArrayColorQuadTriangle(draw_context, mTempSampler,
                                                                         slice);
                    }
                    break;
                }
            }
        } else {
            if (is_depth_target)
                mReduceTarget.applyTextureData(*buffer, 0, 0);
            else
                mColorTarget.applyTextureData(*buffer, 0, 0);

            mRenderBuffer.bind(draw_context);

            switch (mReduceType.ref()) {
            case 1:
                utl::ImageFilter2D::draw2DMinMaxQuadTriangle(draw_context, mTempSampler, true,
                                                             is_depth_target);
                break;
            case 0:
                utl::ImageFilter2D::draw2DMinMaxQuadTriangle(draw_context, mTempSampler, false,
                                                             is_depth_target);
                break;
            case 2:
            case 3:
                if (is_depth_target)
                    utl::ImageFilter2D::drawDepthQuadTriangle(draw_context, mTempSampler);
                else
                    utl::ImageFilter2D::drawTextureQuadTriangle(draw_context, mTempSampler);
                break;
            }
        }

        // The first level is the half resolution map, which feeds the half resolution shadow
        // sampler the scene reads; the second one is the quarter resolution map, which feeds the
        // reduce sampler.
        if (i == 0) {
            mReduceBuffer = buffer;
            mHalfSampler.applyTextureData(*buffer);
        } else {
            mHalfBuffer = buffer;
            mReduceSampler.applyTextureData(*buffer);
        }
        mTempSampler.applyTextureData(*buffer);

        if (!mCreateQuarter.ref())
            break;
    }

    // Without a half resolution shadow map the half resolution level is only the source of the
    // quarter resolution level.
    if (!mCreateHalf.ref()) {
        utl::DynamicTextureAllocator::instance()->free(mReduceBuffer);
        mReduceBuffer = nullptr;
    }
}

// NON_MATCHING: the same buffers are allocated, the same graphics state, render targets, uniform
// values and draws are set up in the same order and the same buffers are released again; only the
// instruction scheduling and the stack layout differ. The original keeps the slice index of the
// pass in a floating point register over the loop and writes it into the single stack slot it also
// builds both blur uniforms in, while this build keeps the slice index in a stack slot of its own
// and gives each of the two blur uniforms a slot of their own, which changes the frame size and
// the order in which the texel sizes and the uniform values are computed.
void ShadowMap::drawVariance(DrawContext* draw_context) const {
    // The variance shadow map is rendered with one pass per slice of the depth buffer.
    const s32 slice_num =
        sead::Mathi::max(mDepthBuffer->getMinSlice_(), static_cast<s32>(mDepthBuffer->getDepth()));
    const auto allocate_type =
        static_cast<utl::DynamicTextureAllocator::AllocateType>(mAllocFromMem1.ref() ? 0 : 1);
    // The variance is stored in two channels, the mean and the variance of the depth.
    const TextureFormat format = TextureFormat::cTextureFormat_R32_G32_float;

    // A single slice is sampled as one texture, every other layout as an array whose slice count
    // is drawn one after the other.
    const TextureType texture_type = mDepthBuffer->getTextureType();
    TextureData* vsm_buffer;
    bool is_array;
    if (texture_type == TextureType::cTextureType_1D_Array) {
        if (mAllocWithoutContext.ref()) {
            vsm_buffer = utl::DynamicTextureAllocator::instance()->allocArrayWithoutContext(
                draw_context, "vsm", format, mSizeW.ref(), mSizeH.ref(), slice_num, 1, nullptr,
                allocate_type, true, false);
        } else {
            vsm_buffer = utl::DynamicTextureAllocator::instance()->allocArray(
                draw_context, "vsm", format, mSizeW.ref(), mSizeH.ref(), slice_num, 1, nullptr,
                allocate_type, true, false);
        }
        is_array = true;
    } else if (texture_type == TextureType::cTextureType_2D) {
        if (mAllocWithoutContext.ref()) {
            vsm_buffer = utl::DynamicTextureAllocator::instance()->allocWithoutContext(
                draw_context, "vsm", format, mSizeW.ref(), mSizeH.ref(), 1, nullptr, allocate_type,
                true, false);
        } else {
            vsm_buffer = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, "vsm", format, mSizeW.ref(), mSizeH.ref(), 1, nullptr, allocate_type,
                true, false);
        }
        is_array = false;
    } else {
        vsm_buffer = mVsmBuffer;
        is_array = true;
    }

    mVsmBuffer = vsm_buffer;
    mVsmSampler.applyTextureData(*vsm_buffer);
    mpCurrentSampler = &mVsmSampler;

    // The blurred variance is rendered into a temporary buffer that is released again below.
    TextureData* vsm_temp;
    if (mAllocWithoutContext.ref()) {
        vsm_temp = utl::DynamicTextureAllocator::instance()->allocWithoutContext(
            draw_context, "vsm_temp", format, mSizeW.ref(), mSizeH.ref(), 1, nullptr, allocate_type,
            true, false);
    } else {
        vsm_temp = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "vsm_temp", format, mSizeW.ref(), mSizeH.ref(), 1, nullptr, allocate_type,
            true, false);
    }
    mDepthBufferWithoutContext = mAllocWithoutContext.ref();

    // The variance shadow map holds color values, so only the red and green channels are written.
    sead::GraphicsContext graphics_context;
    graphics_context.setColorMask((graphics_context.getColorMask() & ~0xF) | 0x3);
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    sead::Viewport viewport(mRenderBuffer);
    viewport.apply(draw_context, mRenderBuffer);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);

    const f32 width = static_cast<f32>(mSizeW.ref());
    const f32 height = static_cast<f32>(mSizeH.ref());
    mRenderBuffer.setVirtualSize(sead::Vector2f(width, height));
    mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width, height));

    // The variance buffer is rendered with the depth buffer as its source, then blurred along both
    // axes with the temporary buffer in between. The array layouts take the slice index as an
    // extra uniform, which is why the two layouts have their own variations of every pass.
    for (s32 slice = 0; slice < slice_num; slice++) {
        // Renders the mean and the variance of the depth of the slice into the variance map.
        ShaderProgram* program = detail::ShaderHolder::instance()
                                     ->getShaderProgram(cVsmProgramIndex)
                                     ->getVariation(is_array ? 1 : 0);
        program->activate(draw_context, true);
        const f32 slice_index = static_cast<f32>(slice);
        UniformLocation* uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &slice_index);

        mTempSampler.applyTextureData(*mDepthBuffer);
        mTempSampler.mSamplerObject.mMagFilter = 0;
        mTempSampler.mSamplerObject.mMinFilter = 0;
        mTempSampler.mSamplerObject.mMipFilter = 0;
        mTempSampler.setDirtyFlag(4);
        mTempSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        mColorTarget.applyTextureData(*vsm_buffer, 0, slice);
        mRenderBuffer.setRenderTargetColor(0, &mColorTarget);
        mRenderBuffer.setRenderTargetDepth(nullptr);
        mRenderBuffer.bind(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));

        // Blurs the variance map horizontally into the temporary buffer.
        program = detail::ShaderHolder::instance()
                      ->getShaderProgram(cVsmProgramIndex)
                      ->getVariation(is_array ? 3 : 2);
        program->activate(draw_context, true);
        const sead::Vector4f blur_x(1.0f / width, 0.0f, height / width, 1.0f);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &blur_x);
        uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &slice_index);

        mTempSampler.applyTextureData(*vsm_buffer);
        mTempSampler.mSamplerObject.mMagFilter = 1;
        mTempSampler.mSamplerObject.mMinFilter = 1;
        mTempSampler.mSamplerObject.mMipFilter = 0;
        mTempSampler.setDirtyFlag(4);
        mTempSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        mColorTarget.applyTextureData(*vsm_temp);
        mRenderBuffer.setRenderTargetColor(0, &mColorTarget);
        mRenderBuffer.setRenderTargetDepth(nullptr);
        mRenderBuffer.bind(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));

        // Blurs the temporary buffer vertically back into the variance map.
        program = detail::ShaderHolder::instance()
                      ->getShaderProgram(cVsmProgramIndex)
                      ->getVariation(is_array ? 5 : 4);
        program->activate(draw_context, true);
        const sead::Vector4f blur_y(0.0f, 1.0f / height, height / width, 1.0f);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &blur_y);
        uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &slice_index);

        mTempSampler.applyTextureData(*vsm_temp);
        mTempSampler.mSamplerObject.mMagFilter = 1;
        mTempSampler.mSamplerObject.mMinFilter = 1;
        mTempSampler.mSamplerObject.mMipFilter = 0;
        mTempSampler.setDirtyFlag(4);
        mTempSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

        mColorTarget.applyTextureData(*vsm_buffer, 0, slice);
        mRenderBuffer.setRenderTargetColor(0, &mColorTarget);
        mRenderBuffer.setRenderTargetDepth(nullptr);
        mRenderBuffer.bind(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));
    }
    mColorTarget.invalidateGPUCache(draw_context);

    // The variance shadow map is complete, so the temporary buffer and the depth and reduced
    // buffers it was rendered from are released again.
    utl::DynamicTextureAllocator::instance()->free(vsm_temp);
    if (mDepthBuffer != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(mDepthBuffer);
        mDepthBuffer = nullptr;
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

void ShadowMap::setSize(const sead::Vector2i& size) {
    mSizeW = sead::Mathi::roundUpPow2(size.x, 8);
    mSizeH = sead::Mathi::roundUpPow2(size.y, 8);
}

void ShadowMap::drawDebug(DrawContext* draw_context, s32 cascade_index,
                          const sead::Matrix44f& shadow_matrix, const sead::Matrix34f& view_matrix,
                          const sead::Matrix44f& projection_matrix) {
    utl::DevTools::drawVisualizedDepth(draw_context, mpCurrentSampler->getTextureData(),
                                       cascade_index, shadow_matrix, view_matrix,
                                       projection_matrix);
}

}  // namespace agl::sdw
