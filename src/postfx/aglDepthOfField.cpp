#include "postfx/aglDepthOfField.h"

#include <nvn/nvn.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "common/aglDrawContext.h"
#include "detail/aglRootNode.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"

namespace agl::pfx {

DepthOfField::DepthOfField()
    : utl::IParameterIO("agldof", 0), mVignetting0(this, 0, "vignetting_shape_0"),
      mVignetting1(this, 1, "vignetting_shape_1") {
    detail::RootNode::setNodeMeta(this, "Icon=SNAPSHOT");
}

DepthOfField::~DepthOfField() = default;

// NON_MATCHING: the same values are stored at the same addresses in the same order; the compiler
// folds the zero terms of the indirect texture transform away and schedules the sin/cos products
// differently.
void DepthOfField::initialize(s32 index, sead::Heap* heap) {
    initializeContextParameterBuffer(index, false, heap);

    mEnable.init(true, "enable", "有効", &mContextObjs[0]);
    addObj(&mContextObjs[0], "dof");

    assignShaderProgram_();

    updateIndirectTexMtx_();

    copyParameterToAllContext(0);

    initVertex_(heap);
    initIndex_(heap);

    mDebugTexturePage.setUp(index, "DepthOfField", heap);
}

// NON_MATCHING: the same vertices are written and the same buffers set up; the compiler assigns
// the GPU memory address temporaries different stack slots and schedules the address computations
// differently.
void DepthOfField::initVertex_(sead::Heap* heap) {
    // The blur mipmap samples a ring of 32 points, the depth mipmap reduces full-screen quads.
    static const s32 cVertexNum[2] = {32, 4};
    // The sampling weight of each of the four reduction levels.
    static const f32 cSampleWeight[4] = {1.0f, 1.0f, 0.0f, 0.0f};

    for (s32 group_index = 0; group_index < 2; group_index++) {
        Group& group = mGroups[group_index];
        const s32 vertex_num = cVertexNum[group_index];

        group.mVertexMemBlock.allocBuffer_(vertex_num * 0x40, heap, 8, MemoryAttribute::Default);

        GPUMemAddr<Vertex> vtx_addr(group.mVertexMemBlock, 0);

        s32 vertex_index = 0;
        for (s32 level = 0; level < 4; level++) {
            const f32 level_f = static_cast<f32>(level);
            const f32 weight = cSampleWeight[level];

            if (group_index == 1) {
                reinterpret_cast<Vertex*>(group.mVertexMemBlock.getAlignmentAddress())[vertex_index]
                    .mPos.set(-1.0f, 1.0f);
                reinterpret_cast<Vertex*>(group.mVertexMemBlock.getAlignmentAddress())[vertex_index]
                    .mParam.set(weight, level_f);
                reinterpret_cast<Vertex*>(
                    group.mVertexMemBlock.getAlignmentAddress())[vertex_index + 1]
                    .mPos.set(-1.0f, -1.0f);
                reinterpret_cast<Vertex*>(
                    group.mVertexMemBlock.getAlignmentAddress())[vertex_index + 1]
                    .mParam.set(weight, level_f);
                reinterpret_cast<Vertex*>(
                    group.mVertexMemBlock.getAlignmentAddress())[vertex_index + 2]
                    .mPos.set(1.0f, -1.0f);
                reinterpret_cast<Vertex*>(
                    group.mVertexMemBlock.getAlignmentAddress())[vertex_index + 2]
                    .mParam.set(weight, level_f);
                reinterpret_cast<Vertex*>(
                    group.mVertexMemBlock.getAlignmentAddress())[vertex_index + 3]
                    .mPos.set(1.0f, 1.0f);
                reinterpret_cast<Vertex*>(
                    group.mVertexMemBlock.getAlignmentAddress())[vertex_index + 3]
                    .mParam.set(weight, level_f);
                vertex_index += 4;
            } else {
                for (s32 i = 0; i < vertex_num; i++) {
                    const f32 angle = static_cast<f32>(i) * (sead::Mathf::pi() * 2.0f) /
                                      static_cast<f32>(vertex_num);
                    reinterpret_cast<Vertex*>(
                        group.mVertexMemBlock.getAlignmentAddress())[vertex_index]
                        .mPos.set(sead::Mathf::cos(angle), sead::Mathf::sin(angle));
                    reinterpret_cast<Vertex*>(
                        group.mVertexMemBlock.getAlignmentAddress())[vertex_index]
                        .mParam.set(weight, level_f);
                    vertex_index++;
                }
            }
        }

        group.mVertexBuffer.setUpBuffer(GPUMemAddr<Vertex>(group.mVertexMemBlock, 0).getVoidAddr(),
                                        0x10, group.mVertexMemBlock.getMemoryBufferSize());
        group.mVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 0,
                                        false);
        group.mVertexBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 8,
                                        false);

        group.mVertexAttribute.create(1, heap);
        group.mVertexAttribute.setVertexStream(0, &group.mVertexBuffer, 0);
        group.mVertexAttribute.setVertexStream(1, &group.mVertexBuffer, 1);
        group.mVertexAttribute.setUp();
    }
}

// NON_MATCHING: the same indices are written and the same index streams set up; the compiler
// schedules the address computations and the index arithmetic differently.
void DepthOfField::initIndex_(sead::Heap* heap) {
    static const s32 cVertexNum[2] = {32, 4};

    for (s32 group_index = 0; group_index < 2; group_index++) {
        Group& group = mGroups[group_index];
        const s32 vertex_num = cVertexNum[group_index];

        group.mIndexMemBlock.allocBuffer_(vertex_num * 0x24, heap, 4, MemoryAttribute::Default);

        GPUMemAddr<u16> idx_addr(group.mIndexMemBlock, 0);

        s32 offset = 0;
        for (s32 layer = 0; layer < 3; layer++) {
            const s32 base = layer * vertex_num;
            for (s32 i = 0; i < vertex_num; i++) {
                const s32 next = (i + 1) % vertex_num;
                reinterpret_cast<u16*>(group.mIndexMemBlock.getAlignmentAddress())[offset + 0] =
                    static_cast<u16>(base + i);
                reinterpret_cast<u16*>(group.mIndexMemBlock.getAlignmentAddress())[offset + 1] =
                    static_cast<u16>(next + base + vertex_num);
                reinterpret_cast<u16*>(group.mIndexMemBlock.getAlignmentAddress())[offset + 2] =
                    static_cast<u16>(next + base);
                reinterpret_cast<u16*>(group.mIndexMemBlock.getAlignmentAddress())[offset + 3] =
                    static_cast<u16>(base + i);
                reinterpret_cast<u16*>(group.mIndexMemBlock.getAlignmentAddress())[offset + 4] =
                    static_cast<u16>(vertex_num + base + i);
                reinterpret_cast<u16*>(group.mIndexMemBlock.getAlignmentAddress())[offset + 5] =
                    static_cast<u16>(next + base + vertex_num);
                offset += 6;
            }
        }

        group.mIndexStream.setUpStream_(
            GPUMemAddr<u16>(group.mIndexMemBlock, 0).getVoidAddr(), cIndexStreamFormat_U16,
            static_cast<u32>(group.mIndexMemBlock.getMemoryBufferSize() / 2));
        group.mIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLES);
    }
}

// NON_MATCHING: the same textures are allocated with the same formats and sizes; the compiler
// evaluates the level checks in a different order and schedules the address computations
// differently.
void DepthOfField::allocBuffer(DrawContext* draw_context, s32 view_index, TextureFormat format,
                               s32 width, s32 height) const {
    Context& context = mContexts.template getBuffer<Context>()[view_index];
    const DepthOfFieldParameter* param = mContextParameters[mMask & view_index];

    const f32 level = param->mLevel.ref();
    // The blur level counts as its lowest step while it floors to zero.
    const bool level_at_zero = sead::Mathf::floor(level) == 0;
    const bool reduce = param->mIndirectEnable.ref() && param->mIndirectTextureData != nullptr &&
                        param->mEnableFar.ref() &&
                        (level_at_zero || param->mEnableIndirectFromFull.ref());

    const s32 mip_level_num = sead::Mathf::ceil(level);
    u32 tex_width = static_cast<u32>(width);
    u32 tex_height = static_cast<u32>(height);
    u32 mip_num;
    if (reduce) {
        mip_num = static_cast<u32>(mip_level_num + 1);
    } else {
        tex_width = static_cast<u32>(static_cast<f32>(width) * param->mBlurMipMapScaleX *
                                     param->mBlurMipMapScale);
        tex_height = static_cast<u32>(param->mBlurMipMapScale * static_cast<f32>(height) *
                                      param->mBlurMipMapScaleY);
        mip_num = static_cast<u32>(sead::Mathi::max(mip_level_num, 1));
    }

    if (param->mEnableReduceDraw.ref() && format == TextureFormat::cTextureFormat_R11_G11_B10_float)
        format = TextureFormat::cTextureFormat_R10_G10_B10_A2_uNorm;

    TextureData* blur_mipmap = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, "dof_blur_mipmap", format, tex_width, tex_height, mip_num, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    context.mBlurMipMapTextureData = blur_mipmap;
    context.mBlurMipMapSampler.applyTextureData(*blur_mipmap);

    if (param->mEnableNear.ref() && param->mDepthBlur.ref() && param->mLevel.ref() > 0.0f) {
        const s32 depth_mip_num = sead::Mathf::ceil(param->mDepthBlurAdd.ref()) + 1;
        TextureData* depth_mipmap = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "dof_depth_mipmap", TextureFormat::cTextureFormat_R8_uNorm,
            static_cast<u32>(width / 2), static_cast<u32>(height / 2),
            static_cast<u32>(depth_mip_num), nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        context.mDepthMipMapTextureData = depth_mipmap;
        context.mDepthMipMapSampler.applyTextureData(*depth_mipmap);
    }
}

void DepthOfField::draw(DrawContext* draw_context, s32 view_index,
                        const RenderBuffer& render_buffer, f32 depth_near, f32 depth_far) const {
    draw(draw_context, view_index, render_buffer, *render_buffer.getRenderTargetDepth(), false,
         depth_near, depth_far);
}

// NON_MATCHING: the same passes are drawn with the same arguments; the compiler places the draw
// argument in a different stack slot and schedules the mipmap decision, the sampler updates and the
// draw calls differently.
void DepthOfField::draw(DrawContext* draw_context, s32 view_index,
                        const RenderBuffer& render_buffer, const TextureData& texture_data,
                        bool is_indirect, f32 depth_near, f32 depth_far) const {
    if (!mEnable.ref())
        return;
    if ((mViewMask & (1 << view_index)) == 0)
        return;

    Context& context = mContexts.template getBuffer<Context>()[view_index];
    const DepthOfFieldParameter* param = mContextParameters[mMask & view_index];

    DrawArg arg;
    arg.mViewIndex = view_index;
    arg.mPass = 0;
    arg.mContext = &context;
    arg.mParam = param;
    arg.mRenderBuffer = &render_buffer;
    arg.mDepthNear = depth_near;
    arg.mDepthFar = depth_far;

    const TextureData& color = *render_buffer.getRenderTargetColor(0);
    arg.mWidth = sead::Mathi::max(static_cast<s32>(color.getWidth()), 1);
    arg.mHeight = sead::Mathi::max(color.getMinHeight_(), static_cast<s32>(color.getHeight()));
    arg.mIsIndirect = is_indirect;

    context.mTextureSampler0.applyTextureData(color);
    context.mTextureSampler1.applyTextureData(texture_data);

    param = mContextParameters[mMask & view_index];
    const f32 level = param->mLevel.ref();
    // The blur mipmap is drawn when any pass that samples it wants a blur radius. Besides the near
    // and far passes, the vignetting blur scales its shape with the mipmap, so it needs it too. The
    // level also counts as blurred while it floors to zero.
    if (((param->mEnableNear.ref() || param->mEnableFar.ref()) &&
         (level > 0.0f ||
          (param->mIndirectEnable.ref() && param->mIndirectTextureData != nullptr &&
           param->mEnableFar.ref() &&
           (sead::Mathf::floor(level) == 0 || param->mEnableIndirectFromFull.ref())))) ||
        param->mEnableVignettingBlur.ref()) {
        if (level > 0.0f ||
            (param->mIndirectEnable.ref() && param->mIndirectTextureData != nullptr &&
             param->mEnableFar.ref() &&
             (sead::Mathf::floor(level) == 0 || param->mEnableIndirectFromFull.ref()))) {
            allocBuffer(draw_context, view_index, color.getTextureFormat(), arg.mWidth,
                        arg.mHeight);

            arg.mPass = 0;
            drawColorMipMap_(draw_context, arg);

            if (param->mEnableNear.ref() && param->mDepthBlur.ref() && param->mLevel.ref() > 0.0f) {
                arg.mPass = 1;
                drawDepthMipMap_(draw_context, arg);
            }

            if (mDrawMode == 2) {
                sead::Viewport viewport(render_buffer);
                render_buffer.bind(draw_context);
                viewport.apply(draw_context, render_buffer);

                sead::GraphicsContext graphics_context;
                graphics_context.setDepthTestEnable(false);
                graphics_context.setDepthWriteEnable(false);
                graphics_context.setBlendEnable(0, false);
                graphics_context.setColorMask(graphics_context.getColorMask() | 0xf);
                graphics_context.apply(draw_context);

                utl::ImageFilter2D::drawTextureMipLevel(
                    draw_context, context.mBlurMipMapSampler, viewport, param->mLevel.ref() - 1.0f,
                    sead::Vector2f::ones * 2.0f, sead::Vector2f::zero);
            } else {
                arg.mPass = 2;
                drawCompose_(draw_context, arg);
            }

            utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();
            if (context.mBlurMipMapTextureData != nullptr) {
                allocator->free(context.mBlurMipMapTextureData);
                context.mBlurMipMapTextureData = nullptr;
            }
            if (context.mDepthMipMapTextureData != nullptr) {
                allocator->free(context.mDepthMipMapTextureData);
                context.mDepthMipMapTextureData = nullptr;
            }
        }
    }

    if (param->mEnableVignettingColor.ref() &&
        ((param->mEnableVignettingBlur.ref() && param->mEnableVignetting2Shape.ref()) ||
         param->mVignettingBlend.ref() != 0 || !param->mEnableVignettingBlur.ref() ||
         param->mLevel.ref() <= 0.0f)) {
        arg.mPass = 3;
        drawVignetting_(draw_context, arg);
    }
}

DepthOfField::TempVignetting::TempVignetting(DepthOfField* owner, s32 index,
                                             const sead::SafeString& name)
    : mType(0, "type", "形状", this), mRange(sead::Vector2f(0.25f, 1.0f), "range", "変化幅", this),
      mScale(sead::Vector2f(1.0f, 1.0f), "scale", "スケール", this),
      mTrans(sead::Vector2f(0.0f, 0.0f), "trans", "オフセット", this), mOwner(owner),
      mIndex(index) {
    owner->addObj(this, name);
}

bool DepthOfField::TempVignetting::preWrite_() const {
    return false;
}

void DepthOfField::TempVignetting::postRead_() {
    DepthOfField* const depth_of_field = mOwner;
    const s32 index = mIndex;
    const s32 type = mType.ref();

    if (index == 0) {
        depth_of_field->mContextParameters[0]->mVignettingShape0.mType = type;
        depth_of_field->mContextParameters[0]->mVignettingShape0.mScale = mScale.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape0.mTrans = mTrans.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape0.mRange = mRange.ref();
    } else {
        depth_of_field->mContextParameters[0]->mVignettingShape1.mType = type;
        depth_of_field->mContextParameters[0]->mVignettingShape1.mScale = mScale.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape1.mTrans = mTrans.ref();
        depth_of_field->mContextParameters[0]->mVignettingShape1.mRange = mRange.ref();
    }

    depth_of_field->assignShaderProgram_();
}

void DepthOfFieldParameter::VignettingShapeParam::initialize(const sead::SafeString& name,
                                                             utl::IParameterObj* param_obj,
                                                             sead::Heap*) {
    mType.init(0, sead::FormatFixedSafeString<32>("%s_type", name.cstr()), "形状", param_obj);
    mRange.init(sead::Vector2f(0.25f, 1.0f),
                sead::FormatFixedSafeString<32>("%s_range", name.cstr()), "変化幅", param_obj);
    mScale.init(sead::Vector2f(1.0f, 1.0f),
                sead::FormatFixedSafeString<32>("%s_scale", name.cstr()), "スケール", param_obj);
    mTrans.init(sead::Vector2f(0.0f, 0.0f),
                sead::FormatFixedSafeString<32>("%s_trans", name.cstr()), "オフセット", param_obj);
}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the depth of field effect in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::DepthOfField,
                                                agl::pfx::DepthOfFieldParameter>;
