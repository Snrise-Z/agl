#include "sdw/aglStaticDepthShadow.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDevTools.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::sdw {

namespace {

/// The shader program the variance shadow map is built with.
constexpr s32 cVarianceShadowMapProgramIndex = 94;

/// The number of times the variance shadow map is blurred.
constexpr s32 cBlurKernel = 3;

/// How many channels the component selection of a sampler has.
constexpr s32 cCompSelNum = 4;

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

/// Applies the depth, blend and color mask state the blur passes of the variance shadow map are
/// drawn with; \a color_mask selects the channels of the render target they write.
void applyBlurGraphicsContext(DrawContext* draw_context, u32 color_mask) {
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setColorMask((graphics_context.getColorMask() & ~0xF) | color_mask);
    graphics_context.apply(draw_context);
}

}  // namespace

StaticDepthShadow::CreateArg::CreateArg()
    : mWidth(512), mDepthFormat(static_cast<s32>(TextureFormat::cTextureFormat_Depth_16)),
      mShadowMapFormat(static_cast<s32>(TextureFormat::cTextureFormat_R16_G16_uNorm)) {}

// NON_MATCHING: the same members are constructed in the same order with the same default values;
// only the order of the scalar default stores and of the address computations differs.
StaticDepthShadow::StaticDepthShadow() {}

// NON_MATCHING: the same members are destroyed in the same order; the original keeps three member
// addresses in callee-saved registers while this build recomputes them, and it calls the light
// camera's destructor through the base camera destructor instead of LookAtCamera's.
StaticDepthShadow::~StaticDepthShadow() {
    if (mTextureMemAddr.isValid()) {
        mTextureMemAddr.deleteGPUMemBlock();
        mTextureMemAddr.invalidate();
    }
}

// NON_MATCHING: the same copies, texture setup, memory block allocation and debug texture page
// setup are done in the same order; only the stack slot of the temporary texture data and the
// order in which the argument's fields are copied differ.
void StaticDepthShadow::initialize(const CreateArg& arg, sead::Heap* heap) {
    if (mTextureMemAddr.isValid()) {
        mTextureMemAddr.deleteGPUMemBlock();
        mTextureMemAddr.invalidate();
    }

    mCreateArg = arg;
    mDepthMapSize = arg.mWidth;
    mVarianceMapSize = arg.mWidth;
    mDepthFormat = arg.mDepthFormat;
    mShadowMapFormat = arg.mShadowMapFormat;

    {
        // The variance shadow map is a plain texture, so its storage size and alignment are
        // measured to allocate the GPU memory block it lives in.
        TextureData texture_data;
        texture_data.initialize_(TextureType::cTextureType_2D,
                                 static_cast<TextureFormat>(arg.mShadowMapFormat), arg.mWidth,
                                 arg.mWidth, 1, 1, TextureAttribute(), MultiSampleType(), true);

        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(texture_data.getStorageSize(), heap, texture_data.getAlignment(),
                            MemoryAttribute::Default);
        mTextureMemAddr = GPUMemAddrBase(*block, 0);
        mTextureMemAddr.invalidateCPUCache(texture_data.getStorageSize());
    }

    mVarianceTexture.initialize_(
        TextureType::cTextureType_2D, static_cast<TextureFormat>(mShadowMapFormat),
        mVarianceMapSize, mVarianceMapSize, 1, 1, TextureAttribute(), MultiSampleType(), true);
    mVarianceTexture.setImagePtr(mTextureMemAddr.getVoidAddr(), 0);
    mVarianceTarget.applyTextureData(mVarianceTexture);
    mVarianceSampler.applyTextureData(mVarianceTexture);

    mDebugTexturePage.setUp(1, "StaticDepthShadow", heap);
}

// NON_MATCHING: the same camera, projection and matrix are computed with the same values; the
// extents are computed in a different order and kept in different floating point registers, which
// changes the frame layout.
void StaticDepthShadow::updateShadowMatrix() {
    // The light camera sits in the center of the shadow box and looks along the direction of the
    // light, so only its rotation matters for the extents of the box.
    const sead::Vector3f center = mShadowBox.getCenter();
    mCamera.setPos(center);
    mCamera.setAt(center + mLightDir);
    mCamera.setUp(sead::Vector3f::ez);
    mCamera.normalizeUp();
    mCamera.updateViewMatrix();

    const f32 half_x = mShadowBox.getHalfSizeX();
    const f32 half_y = mShadowBox.getHalfSizeY();
    const f32 half_z = mShadowBox.getHalfSizeZ();
    sead::Vector3f corners[4] = {
        sead::Vector3f(half_x, half_y, half_z),
        sead::Vector3f(half_x, -half_y, half_z),
        sead::Vector3f(half_x, half_y, -half_z),
        sead::Vector3f(half_x, -half_y, -half_z),
    };

    const sead::Matrix34f& view_matrix = mCamera.getMatrix();
    f32 extent_x = -sead::Mathf::maxNumber();
    f32 extent_y = -sead::Mathf::maxNumber();
    f32 extent_z = -sead::Mathf::maxNumber();
    for (s32 i = 0; i < 4; i++) {
        sead::Vector3f& corner = corners[i];
        const sead::Vector3f point = corner;
        corner.x = view_matrix.m[0][0] * point.x + view_matrix.m[0][1] * point.y +
                   view_matrix.m[0][2] * point.z;
        corner.y = view_matrix.m[1][0] * point.x + view_matrix.m[1][1] * point.y +
                   view_matrix.m[1][2] * point.z;
        corner.z = view_matrix.m[2][0] * point.x + view_matrix.m[2][1] * point.y +
                   view_matrix.m[2][2] * point.z;
        extent_x = sead::Mathf::max(extent_x, sead::Mathf::abs(corner.x));
        extent_y = sead::Mathf::max(extent_y, sead::Mathf::abs(corner.y));
        extent_z = sead::Mathf::max(extent_z, sead::Mathf::abs(corner.z));
    }

    // The box is symmetric around the camera, so the extents are symmetric around the depth axis
    // as well.
    mNear = -extent_z;
    mFar = extent_z;
    mProjection.setNear(-extent_z);
    mProjection.setFar(extent_z);
    mProjection.setTBLR(extent_y, -extent_y, -extent_x, extent_x);

    mShadowMatrix.setMul(mProjection.getProjectionMatrix(), mCamera.getMatrix());

    // The shadow map is sampled in texture space, whose origin is the top left corner of the map,
    // so the clip space of the projection is biased into [0, 1].
    const sead::Matrix44f texture_bias(0.5f, 0.0f, 0.0f, 0.5f, 0.0f, -0.5f, 0.0f, 0.5f, 0.0f, 0.0f,
                                       0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f);
    mShadowMatrix.setMul(texture_bias, mShadowMatrix);
}

// NON_MATCHING: the same textures, render buffers, samplers and clear are set up in the same order;
// only instruction scheduling and register allocation differ.
void StaticDepthShadow::begin(DrawContext* draw_context) const {
    mpCurrentSampler = &mVarianceSampler;

    mDepthBuffer = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, "static_shadow_depth", static_cast<TextureFormat>(mDepthFormat),
        mDepthMapSize, mDepthMapSize, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(mIsAllocateMem2), true, false);

    mDepthTarget.applyTextureData(*mDepthBuffer);

    const f32 depth_size = static_cast<f32>(mDepthMapSize);
    mDepthRenderBuffer.setRenderTargetDepth(&mDepthTarget);
    mDepthRenderBuffer.setVirtualSize(sead::Vector2f(depth_size, depth_size));
    mDepthRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, depth_size, depth_size));

    mDepthSampler.applyTextureData(*mDepthBuffer);
    mDepthSampler.mSamplerObject.mWrapModeS = 7;
    mDepthSampler.mSamplerObject.mWrapModeT = 7;
    mDepthSampler.mSamplerObject.mWrapModeR = 7;
    mDepthSampler.setDirtyFlag(2);

    sead::Viewport viewport(mDepthRenderBuffer);
    viewport.apply(draw_context, mDepthRenderBuffer);
    mDepthRenderBuffer.bind(draw_context);
    mDepthRenderBuffer.clear(draw_context, sead::FrameBuffer::cDepth, sead::Color4f::cBlack, 1.0f,
                             0);

    const f32 variance_size = static_cast<f32>(mVarianceMapSize);
    mVarianceRenderBuffer.setRenderTargetColor(0, &mVarianceTarget);
    mVarianceRenderBuffer.setVirtualSize(sead::Vector2f(variance_size, variance_size));
    mVarianceRenderBuffer.setPhysicalArea(
        sead::BoundBox2f(0.0f, 0.0f, variance_size, variance_size));
    mVarianceSampler.mSamplerObject.mWrapModeS = 7;
    mVarianceSampler.mSamplerObject.mWrapModeT = 7;
    mVarianceSampler.mSamplerObject.mWrapModeR = 7;
    mVarianceSampler.setDirtyFlag(2);

    mBlurRenderBuffer.setRenderTargetColor(0, &mBlurTarget);
    mBlurRenderBuffer.setVirtualSize(sead::Vector2f(variance_size, variance_size));
    mBlurRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, variance_size, variance_size));
    mBlurSampler.mSamplerObject.mWrapModeS = 7;
    mBlurSampler.mSamplerObject.mWrapModeT = 7;
    mBlurSampler.mSamplerObject.mWrapModeR = 7;
    mBlurSampler.setDirtyFlag(2);
}

// NON_MATCHING: the same texture setup, graphics state, program, sampler, uniform, attribute and
// draw are issued in the same order; only the frame layout and the stack slot of the GPU memory
// address differ.
void StaticDepthShadow::drawVarianceShadowMap_(DrawContext* draw_context) const {
    mDepthTarget.invalidateGPUCache(draw_context);

    mVarianceTexture.initialize_(
        TextureType::cTextureType_2D, static_cast<TextureFormat>(mShadowMapFormat),
        mVarianceMapSize, mVarianceMapSize, 1, 1, TextureAttribute(), MultiSampleType(), true);
    mVarianceTexture.setImagePtr(mTextureMemAddr.getVoidAddr(), 0);
    mVarianceTarget.applyTextureData(mVarianceTexture);
    mVarianceSampler.applyTextureData(mVarianceTexture);

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    mVarianceRenderBuffer.bind(draw_context);
    sead::Viewport viewport(mVarianceRenderBuffer);
    viewport.apply(draw_context, mVarianceRenderBuffer);

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cVarianceShadowMapProgramIndex);
    program->activate(draw_context, true);

    // The variance of a depth value is built from the linear depth of the depth map, so the near
    // and far plane of the projection are handed to the shader.
    const TextureSampler depth_sampler(*mDepthBuffer);
    program->validate_();
    depth_sampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

    const sead::Vector4f depth_param(mNear, 1.0f - mNear / mFar, mNear, 1.0f / (mFar - mNear));
    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &depth_param);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    mVarianceTarget.invalidateGPUCache(draw_context);
}

// NON_MATCHING: the same blur passes with the same render buffers, component selections and
// graphics state are drawn in the same order; the original builds one graphics context per branch
// while this build shares the common setup of the two branches, and the frame layout differs.
void StaticDepthShadow::drawBlur_(DrawContext* draw_context, s32 blur_mode) const {
    sead::Viewport viewport(mBlurRenderBuffer);
    viewport.apply(draw_context, mBlurRenderBuffer);

    for (s32 i = 0; i < mBlurNum; i++) {
        // The mean of the depth is the red channel of the variance shadow map, the variance the
        // green one. The first pass of a channel blurs it horizontally into the temporary map.
        if (blur_mode == 0) {
            applyBlurGraphicsContext(draw_context, 0x1);
            mVarianceSampler.markCompSelDirty();
            mVarianceSampler.setCompSel(
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_R,
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_R);
        } else {
            applyBlurGraphicsContext(draw_context, 0x1);
            mVarianceSampler.markCompSelDirty();
            mVarianceSampler.setCompSel(
                TextureCompSel::cTextureCompSel_G, TextureCompSel::cTextureCompSel_G,
                TextureCompSel::cTextureCompSel_G, TextureCompSel::cTextureCompSel_G);
        }

        mBlurRenderBuffer.bind(draw_context);
        utl::ImageFilter2D::drawGaussian(
            draw_context, mVarianceSampler, viewport,
            static_cast<utl::ImageFilter2D::GaussianKernel>(cBlurKernel), true, true,
            sead::Vector2f::zero);
        mBlurRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);

        // The second pass blurs the temporary map vertically back into the channel of the
        // variance shadow map that is being blurred.
        if (blur_mode == 0) {
            applyBlurGraphicsContext(draw_context, 0x1);
            mBlurSampler.markCompSelDirty();
            mBlurSampler.setCompSel(
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_R,
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_R);
        } else {
            applyBlurGraphicsContext(draw_context, 0x2);
            mBlurSampler.markCompSelDirty();
            mBlurSampler.setCompSel(
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_R,
                TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_R);
        }

        mVarianceRenderBuffer.bind(draw_context);
        utl::ImageFilter2D::drawGaussian(
            draw_context, mBlurSampler, viewport,
            static_cast<utl::ImageFilter2D::GaussianKernel>(cBlurKernel), false, true,
            sead::Vector2f::zero);
        mVarianceRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
    }
}

// NON_MATCHING: the same variance map build, buffer allocation, blur passes, component selections
// and buffer releases are done in the same order; only instruction scheduling and register
// allocation differ.
void StaticDepthShadow::end(DrawContext* draw_context) const {
    drawVarianceShadowMap_(draw_context);

    utl::DynamicTextureAllocator::instance()->free(mDepthBuffer);
    mDepthBuffer = nullptr;

    // The channels of the variance shadow map are blurred one after the other through a temporary
    // map of the same size that only holds the channel that is being blurred.
    TextureFormat buffer_format;
    switch (mShadowMapFormat) {
    case static_cast<s32>(TextureFormat::cTextureFormat_R8_uNorm):
        buffer_format = TextureFormat::cTextureFormat_R8_uNorm;
        break;
    case static_cast<s32>(TextureFormat::cTextureFormat_R16_G16_uNorm):
        buffer_format = TextureFormat::cTextureFormat_R16_uNorm;
        break;
    case static_cast<s32>(TextureFormat::cTextureFormat_R16_G16_float):
        buffer_format = TextureFormat::cTextureFormat_R16_float;
        break;
    default:
        buffer_format = TextureFormat::cTextureFormat_R32_float;
        break;
    }

    mVarianceBuffer = utl::DynamicTextureAllocator::instance()->alloc(
        draw_context, "static_shadow_variance", buffer_format, mVarianceMapSize, mVarianceMapSize,
        1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(mIsAllocateMem2), true,
        false);

    mBlurTarget.applyTextureData(*mVarianceBuffer);
    mBlurSampler.applyTextureData(*mVarianceBuffer);

    drawBlur_(draw_context, 0);
    drawBlur_(draw_context, 1);

    // The model shader reads the mean of the depth from the red channel and the variance from the
    // green one, which the component selection of the shadow map moves into the blue and alpha
    // channels.
    mVarianceSampler.setCompSelDefault();
    mVarianceSampler.setCompSel(
        TextureCompSel::cTextureCompSel_Zero, TextureCompSel::cTextureCompSel_One,
        TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_G);
    mVarianceTexture.setCompSel(
        TextureCompSel::cTextureCompSel_R, TextureCompSel::cTextureCompSel_G,
        TextureCompSel::cTextureCompSel_Zero, TextureCompSel::cTextureCompSel_One);

    mIsEnable = mIsEnableAlways;

    utl::DynamicTextureAllocator::instance()->free(mVarianceBuffer);
    mVarianceBuffer = nullptr;
}

void StaticDepthShadow::drawDebug(DrawContext* draw_context, const sead::Matrix34f& view_matrix,
                                  const sead::Matrix44f& projection_matrix) const {
    if (!mIsDrawDebug)
        return;

    utl::DevTools::drawCameraAndFrustum(draw_context, mCamera, mProjection, view_matrix,
                                        projection_matrix, true, sead::Color4f::cWhite,
                                        sead::Color4f::cWhite, 1.0f);
}

}  // namespace agl::sdw
