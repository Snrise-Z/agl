#include "postfx/aglFilterAA.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMatrix.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "common/aglDrawContext.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureEnum.h"
#include "common/aglTextureImage.h"
#include "detail/aglRootNode.h"
#include "detail/aglSMAAResTextureGenerator.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::pfx {

namespace {

/// The values the boolean, quality and fetch type variation macros take, in the order of their
/// value index.
const char* const cMacroValues[] = {"0", "1", "2", "3", "4", "5", "6"};

/// The subpixel and edge-detection scales the fxaa_detect_edge_quarity value selects, in the
/// order of the value index.
const f32 cFxaaEdgeScale[3] = {0.2f, 0.125f, 0.1f};
const f32 cFxaaSubpixScale[3] = {0.1f, 0.0625f, 0.05f};

/// The local contrast adaptations and the line detection thresholds the smaa_line_detect_qa value
/// selects, in the order of the value index.
const f32 cSmaaLineDetectLocalAdopt[3] = {2.5f, 2.25f, 2.0f};
const f32 cSmaaLineDetectThreshold[3] = {0.15f, 0.1f, 0.075f};

/// The number of texels a thread group of the SMAA compute passes covers.
const sead::Vector2f cSmaaThreadGroupSize(16.0f, 16.0f);

/// The gamma the reprojected colour is written with on an sRGB output.
constexpr f32 cSRGBGamma = 0.45454544f;

/// The diagonal of the unit square, the reprojection move limit is scaled with.
constexpr f32 cSqrt2 = 1.4142135f;

/// Converts a clip space position into the texture space of the same view: the x and y axes are
/// halved around the half texel offset and the y axis is flipped.
const sead::Matrix44f cClipToTextureMatrix(0.5f, 0.0f, 0.0f, 0.5f, 0.0f, -0.5f, 0.0f, 0.5f, 0.0f,
                                           0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);

/// The index stream of the quad triangle the passes of the effect are drawn over.
const IndexStream& getQuadTriangleIndexStream() {
    return utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
        utl::PrimitiveShape::DrawType::Solid);
}

/// The size a texture of the effect is rendered with: at least one texel in each direction.
sead::Vector2f calcTextureSize(const TextureData& texture) {
    const u32 width = sead::Mathu::max(static_cast<u32>(texture.getWidth()), 1u);
    const u32 height = static_cast<u32>(
        sead::Mathi::max(texture.getMinHeight_(), static_cast<s32>(texture.getHeight())));
    return sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height));
}

/// Binds the view of a uniform block the pass of a draw runs with.
void bindUniformBlock(DrawContext* draw_context, const UniformBlock& block,
                      const ShaderLocation& location) {
    const u64 addr = nvnBufferGetAddress(block.getBufferObj()) +
                     block.mViewStride * block.mViewIndex * block.mStride;
    block.setUniform(draw_context, reinterpret_cast<u64>(&addr), location, 0, block.mSize);
}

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

FilterAA::Context::Context() {}

// NON_MATCHING: the same members are destroyed in the same order; only the compiler's scheduling
// of the address computations and its choice of scratch register for the GPUMemBlock vtable
// pointer differ.
FilterAA::Context::~Context() {}

// NON_MATCHING: code generation only. Every program table, parameter and flag is initialized with
// the same name, label, meta and value in the same order; the difference is that this compiler
// materializes the four luminance weights as immediate values where the original loads them from
// a constant object, which also changes the order the alpha ratio and the members around it are
// stored in.
FilterAA::FilterAA()
    : utl::IParameterIO("aglfila", 0), mFxaaLumaPrograms{}, mFxaaPrograms{},
      mFxaaReprojectionPrograms{}, mFxaaDebugPrograms{}, mSmaaLineDetectionPrograms{},
      mSmaaWeightCalculationPrograms{}, mSmaaComposeProgram(nullptr), mSmaaResolvePrograms{},
      mSmaaCLineDetectionPrograms{}, mSmaaCWeightCalculationPrograms{}, mSmaaCUtilityPrograms{},
      mAntialiasType(0, "antialias_type", "タイプ", &mParameter),
      mEnable(true, "enable", "有効", &mParameter),
      mFxaaDetectEdgeQuality(0, "fxaa_detect_edge_qa", "エッジ抽出クォリティ", &mParameter),
      mFxaaFetchTextureQuality(1, "fxaa_fetcht_qa", "テクスチャフェッチのクォリティ", &mParameter),
      mSubpixParam(0.15f, "subpix_param", "サブピクセル処理時のオフセット",
                   "Min = 0.0, Max = 0.5, Mode = MinMaxLock", &mParameter),
      mMaxSpan(3.0f, "max_span", "ぼかし最大半径", "Min = 0.0, Max = 5.0", &mParameter),
      mSpanMultiply(1.0f, "span_multiply", "ぼかし時の倍率", "Min = 0.1, Max = 5.0", &mParameter),
      mSpanMinimum(0.04f, "span_minimum", "ぼかし時の最小半径（0.1 px 単位）",
                   "Min = 0.0, Max = 0.1", &mParameter),
      mFxaaReprojection(true, "fxaa_reprojection", "リプロジェクション", &mParameter),
      mFxaaReprojectionMoveLimit(8.0f, "fxaa_reprojection_move_limit",
                                 "リプロジェクション時の最大追跡ピクセル数", "Min = 1, Max = 16",
                                 &mParameter),
      mSmaaVariation(0, "smaa_variation", "バリエーション", &mParameter),
      mSmaaDetectEdgeQuality(0, "smaa_detect_edge_qa", "エッジ抽出クォリティ", &mParameter),
      mSmaaLineDetectQuality(2, "smaa_line_detect_qa", "ライン検出クォリティ", &mParameter),
      mSmaaLineDetectThreshold(0.075f, "smaa_line_detect_th", "ライン検出閾値", &mParameter),
      mSmaaLineDetectLocalAdopt(2.0f, "smaa_line_detect_local_adopt", "局所エッジ閾値",
                                &mParameter),
      mSmaaWeightCalcQuality(0, "smaa_weight_calc_qa", "重み計算クォリティ", &mParameter),
      mSmaaVelocityPenaltyScale(1.0f, "smaa_velocity_penalty_scale", "ベロシティによるペナルティ",
                                &mParameter),
      mDepthMaskFunc(7u, "depth_mask_func", "デプステストの関数", &mParameter),
      mDepthMaskReference(1.0f, "depth_mask_reference", "設定するデプス値", "Min = 0.0, Max = 1.0",
                          &mParameter),
      mLuminanceWeight(0.299f, 0.587f, 0.114f, 0.0f), mAlphaRatio(1.0f), mpCallback(nullptr),
      mDebugNo(0), mAllocateType(1), mBindAllTargets(false), mAllowTemporaryTarget(false),
      mUseLuminanceMap(false), mSmaaUseComputeStorage(false), mSmaaEncodePosStorage(false),
      mSmaaUseCompute(true), mSmaaUseComputeUtility(false), mSmaaEnableDepthEdge(true),
      mSmaaDiscardableEdge(true) {
    addObj(&mParameter, "filter_aa");
    detail::RootNode::setNodeMeta(this, "Icon=CIRCLE_BLACK");

    mSubpixParam = 0.15f;
    mSpanMinimum = 0.04f;
    mFxaaDetectEdgeQuality = 0;
    mFxaaFetchTextureQuality = 1;
    mMaxSpan = 3.0f;
    mSpanMultiply = 1.0f;
    mFxaaReprojection = true;
    mFxaaReprojectionMoveLimit = 8.0f;
    mDepthMaskReference = 1.0f;
    mReserved = 0;
    mDepthMaskFunc = 8u;
}

// NON_MATCHING: code generation only. The same SMAA memory blocks, history buffers, contexts and
// debug texture page are released in the same order; the difference is that this compiler keeps
// the addresses of the two SMAA memory blocks in registers across the emptiness checks, which
// needs one more callee-saved register, so the frame layout and the register assignment differ.
FilterAA::~FilterAA() {
    if (mSmaaAreaTextureMemBlock.isValid() && mSmaaSearchTextureMemBlock.isValid()) {
        mSmaaAreaTextureMemBlock.freeBuffer();
        mSmaaSearchTextureMemBlock.freeBuffer();
    }

    for (s32 i = 0; i < mContexts.size(); ++i) {
        Context& context = mContexts[i];
        for (s32 j = 0; j < 2; ++j) {
            Context::History& history = context.getHistory_(j);
            if (history.mMemBlock.isValid())
                history.mMemBlock.freeBuffer();
        }
        context.mHistoryNum = 0;
        context.mHistoryIndex = 0;
    }

    mContexts.freeBuffer();
    mDebugTexturePage.cleanUp();
}

// NON_MATCHING: the logic is identical; only code generation differs. The compiler loads the
// identity matrices through their address instead of straight from their constant data, which
// changes the frame size and register allocation; it schedules the context address computations
// differently, folds the bounds clamp the original keeps on the program table indices, and uses
// post-increment stores for the tables the original stores with an index.
void FilterAA::initialize(const InitializeArg& arg, sead::Heap* heap) {
    mContexts.tryAllocBuffer(arg.mContextNum, heap, 8);

    for (s32 i = 0; i < mContexts.size(); ++i) {
        mContexts[i].mIsEnable = true;
        mContexts[i].mHistoryNum = 0;
        mContexts[i].mHistoryIndex = 0;

        mContexts[i].mProjectionMatrix = sead::Matrix44f::ident;
        mContexts[i].mViewMatrix = sead::Matrix34f::ident;
        mContexts[i].mPrevProjectionMatrix = sead::Matrix44f::ident;
        mContexts[i].mPrevViewMatrix = sead::Matrix34f::ident;

        mContexts[i].mGraphicsContext.setAlphaTestEnable(false);
        mContexts[i].mGraphicsContext.setDepthFunc(
            static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
        mContexts[i].mGraphicsContext.setBlendEnableMask(0);
        mContexts[i].mGraphicsContext.setDepthTestEnable(false);
        mContexts[i].mGraphicsContext.setDepthWriteEnable(false);
        mContexts[i].mGraphicsContext.setColorMask(0xf);
        mContexts[i].mGraphicsContext.setCullingMode(
            static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));

        mContexts[i].mFlags = 0;
        mContexts[i].mIsReserved0 = false;
        mContexts[i].mReserved1 = sead::Vector2f(0.0f, 0.0f);

        Context& context = mContexts[i];
        // The dummy image is a single 1x1 R32_UINT texel; the passes only bind it so the image
        // slot they do not write stays valid.
        context.mDummyTextureData.initialize_(
            TextureType::cTextureType_1D, TextureFormat::cTextureFormat_R32_uInt, 1, 1, 1, 1,
            static_cast<TextureAttribute>(0), static_cast<MultiSampleType>(0), true);
        TextureDataAccessor* dummy_texture =
            static_cast<TextureDataAccessor*>(&context.mDummyTextureData);
        dummy_texture->mSurface.calcSizeAndAlignment();
        context.mDummyTextureMemBlock.allocBuffer_(dummy_texture->mSurface.mStorageSize, heap,
                                                   dummy_texture->mSurface.mAlignment,
                                                   MemoryAttribute::CompressibleMemory);
        // The original builds, but does not use, this address here.
        GPUMemAddrBase dummy_addr(context.mDummyTextureMemBlock, 0);
        context.mDummyTextureData.setImagePtr(
            GPUMemAddrBase(context.mDummyTextureMemBlock, 0).getVoidAddr(), 0);

        context.mUniformBlock.startDeclare(6, heap);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mUniformBlock.create(heap, 3, 1);

        context.mShaderStorageBlock.startDeclare(1, heap);
        context.mShaderStorageBlock.declare_(UniformBlock::Type_U32, 3, 0, 1);
        context.mShaderStorageBlock.create(heap, 1, 1);

        const u32 zero = 0;
        context.mShaderStorageBlock.setData_(context.mShaderStorageBlock.mGpuAddr, 0, &zero, 0, 1);
        context.mShaderStorageBlock.setData_(context.mShaderStorageBlock.mGpuAddr, 0, &zero, 1, 1);
        context.mShaderStorageBlock.setData_(context.mShaderStorageBlock.mGpuAddr, 0, &zero, 2, 1);

        const GPUMemAddrBase storage_addr(context.mShaderStorageBlock.mMemAddr,
                                          context.mShaderStorageBlock.mViewIndex *
                                              context.mShaderStorageBlock.mViewStride *
                                              context.mShaderStorageBlock.mStride);
        storage_addr.flushCPUCache(context.mShaderStorageBlock.mSize);
    }

    if (arg.mHistoryBufferSize != 0 && arg.mHistoryBufferNum != 0) {
        for (s32 i = 0; i < mContexts.size(); ++i) {
            Context& context = mContexts[i];
            for (s32 j = 0; j < arg.mHistoryBufferNum; ++j) {
                Context::History& history = context.getHistory_(j);
                history.mMemBlock.allocBuffer_(arg.mHistoryBufferSize, heap, 0x2000,
                                               MemoryAttribute::Default);
                // The original builds, but does not use, this address here.
                GPUMemAddrBase history_addr(history.mMemBlock, 0);
                history.mIsValid = false;
            }
            context.mHistoryNum = arg.mHistoryBufferNum;
            context.mHistoryIndex = 0;
        }
    }

    {
        // fxaa_luma: FETCH_TYPE 0 reads a single texel, FETCH_TYPE 5 the full filter kernel.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(73);
        const char* names[] = {"FETCH_TYPE"};
        const char* values[] = {"0"};
        mFxaaLumaPrograms[0] = program->getVariation(1, names, values);
        values[0] = "5";
        mFxaaLumaPrograms[1] = program->getVariation(1, names, values);
    }

    {
        // fxaa: FXAA_TYPE, ENABLE_ALPHA_OUT and FETCH_TYPE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(72);
        const char* names[] = {"FXAA_TYPE", "ENABLE_ALPHA_OUT", "FETCH_TYPE"};
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"0", "0", cMacroValues[fetch]};
            mFxaaPrograms[0][0][fetch] = program->getVariation(3, names, values);
        }
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"0", "1", cMacroValues[fetch]};
            mFxaaPrograms[0][1][fetch] = program->getVariation(3, names, values);
        }
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"1", "0", cMacroValues[fetch]};
            mFxaaPrograms[1][0][fetch] = program->getVariation(3, names, values);
        }
        for (s32 fetch = 0; fetch < 7; ++fetch) {
            const char* values[] = {"1", "1", cMacroValues[fetch]};
            mFxaaPrograms[1][1][fetch] = program->getVariation(3, names, values);
        }
    }

    {
        // fxaa_reprojection: FXAA_TYPE, USE_NORMALIZED_LINEAR_DEPTH, ENABLE_ALPHA_OUT and
        // FETCH_TYPE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(74);
        const char* names[] = {"FXAA_TYPE", "USE_NORMALIZED_LINEAR_DEPTH", "ENABLE_ALPHA_OUT",
                               "FETCH_TYPE"};
        for (s32 fxaa = 0; fxaa < 2; ++fxaa) {
            for (s32 normalized_depth = 0; normalized_depth < 2; ++normalized_depth) {
                for (s32 fetch = 0; fetch < 7; ++fetch) {
                    const char* values[] = {cMacroValues[fxaa], cMacroValues[normalized_depth], "0",
                                            cMacroValues[fetch]};
                    mFxaaReprojectionPrograms[fxaa][normalized_depth][0][fetch] =
                        program->getVariation(4, names, values);
                }
                for (s32 fetch = 0; fetch < 7; ++fetch) {
                    const char* values[] = {cMacroValues[fxaa], cMacroValues[normalized_depth], "1",
                                            cMacroValues[fetch]};
                    mFxaaReprojectionPrograms[fxaa][normalized_depth][1][fetch] =
                        program->getVariation(4, names, values);
                }
            }
        }
    }

    {
        // fxaa_debug: FXAA_TYPE, FETCH_TYPE and DEBUG_NO 1 to 3.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(75);
        const char* names[] = {"FXAA_TYPE", "FETCH_TYPE", "DEBUG_NO"};
        for (s32 fxaa = 0; fxaa < 2; ++fxaa) {
            for (s32 fetch = 0; fetch < 7; ++fetch) {
                const char* values[] = {cMacroValues[fxaa], cMacroValues[fetch], "1"};
                mFxaaDebugPrograms[fxaa][fetch][0] = program->getVariation(3, names, values);
                values[2] = "2";
                mFxaaDebugPrograms[fxaa][fetch][1] = program->getVariation(3, names, values);
                values[2] = "3";
                mFxaaDebugPrograms[fxaa][fetch][2] = program->getVariation(3, names, values);
            }
        }
    }

    {
        // smaa_line_detection: IS_EDGE_DETECTION_DISCARDABLE and IS_EDGE_DETECTION_OUTPUT_DEPTH.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(78);
        const char* names[] = {"IS_EDGE_DETECTION_DISCARDABLE", "IS_EDGE_DETECTION_OUTPUT_DEPTH"};
        const char* values[] = {"0", "0"};
        mSmaaLineDetectionPrograms[0][0] = program->getVariation(2, names, values);
        values[1] = "1";
        mSmaaLineDetectionPrograms[0][1] = program->getVariation(2, names, values);
        values[0] = "1";
        values[1] = "0";
        mSmaaLineDetectionPrograms[1][0] = program->getVariation(2, names, values);
        values[1] = "1";
        mSmaaLineDetectionPrograms[1][1] = program->getVariation(2, names, values);
    }

    {
        // smaa_weight_calculation: IS_WEIGHT_CALCULATION_TINY_AREA and WEIGHT_CALCULATION_QUALITY.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(79);
        const char* names[] = {"IS_WEIGHT_CALCULATION_TINY_AREA", "WEIGHT_CALCULATION_QUALITY"};
        for (s32 tiny_area = 0; tiny_area < 2; ++tiny_area) {
            const char* values[] = {cMacroValues[tiny_area], "0"};
            mSmaaWeightCalculationPrograms[tiny_area][0] = program->getVariation(2, names, values);
            values[1] = "1";
            mSmaaWeightCalculationPrograms[tiny_area][1] = program->getVariation(2, names, values);
            values[1] = "2";
            mSmaaWeightCalculationPrograms[tiny_area][2] = program->getVariation(2, names, values);
            values[1] = "3";
            mSmaaWeightCalculationPrograms[tiny_area][3] = program->getVariation(2, names, values);
        }
    }

    // smaa_compose has a single variation.
    mSmaaComposeProgram = detail::ShaderHolder::instance()->getShaderProgram(80);

    {
        // smaa_resolve: IS_REPROJECTION.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(81);
        const char* names[] = {"IS_REPROJECTION"};
        const char* values[] = {"0"};
        mSmaaResolvePrograms[0] = program->getVariation(1, names, values);
        values[0] = "1";
        mSmaaResolvePrograms[1] = program->getVariation(1, names, values);
    }

    {
        // smaac_line_detection: IS_ENCODE_POS_STORAGE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(82);
        const char* names[] = {"IS_ENCODE_POS_STORAGE"};
        const char* values[] = {"0"};
        mSmaaCLineDetectionPrograms[0] = program->getVariation(1, names, values);
        values[0] = "1";
        mSmaaCLineDetectionPrograms[1] = program->getVariation(1, names, values);
    }

    {
        // smaac_weight_calculation: IS_WEIGHT_CALCULATION_TINY_AREA, WEIGHT_CALCULATION_QUALITY
        // and IS_ENCODE_POS_STORAGE.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(83);
        const char* names[] = {"IS_WEIGHT_CALCULATION_TINY_AREA", "WEIGHT_CALCULATION_QUALITY",
                               "IS_ENCODE_POS_STORAGE"};
        for (s32 quality = 0; quality < 4; ++quality) {
            const char* values[] = {"0", cMacroValues[quality], "0"};
            mSmaaCWeightCalculationPrograms[0][quality][0] =
                program->getVariation(3, names, values);
            values[2] = "1";
            mSmaaCWeightCalculationPrograms[0][quality][1] =
                program->getVariation(3, names, values);
        }
        for (s32 quality = 0; quality < 4; ++quality) {
            const char* values[] = {"1", cMacroValues[quality], "0"};
            mSmaaCWeightCalculationPrograms[1][quality][0] =
                program->getVariation(3, names, values);
            values[2] = "1";
            mSmaaCWeightCalculationPrograms[1][quality][1] =
                program->getVariation(3, names, values);
        }
    }

    {
        // smaac_utility: STEP 2 or 4.
        ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(84);
        const char* names[] = {"STEP"};
        const char* values[] = {"2"};
        mSmaaCUtilityPrograms[0] = program->getVariation(1, names, values);
        values[0] = "4";
        mSmaaCUtilityPrograms[1] = program->getVariation(1, names, values);
    }

    if (arg.mAllocSMAAResourceTextures)
        allocSMAAResourceTextures(heap);

    mDebugTexturePage.setUp(arg.mContextNum, "FilterAA", heap);
}

// NON_MATCHING: code generation only. The same textures are allocated and set up, and the same
// samplers get the same filter state and dirty flag and are updated in the same order; the
// difference is that this compiler builds the temporary GPU address of each generator call in a
// stack slot of its own and copies it into the by-value argument instead of building it in the
// argument slot, and it assigns the two sampler addresses to the other callee-saved registers.
void FilterAA::allocSMAAResourceTextures(sead::Heap* heap) {
    {
        mSmaaAreaTextureMemBlock.allocBuffer_(
            detail::SMAAResTextureGenerator::getAreaTextureImageByteSize(), heap, 0x2000,
            MemoryAttribute::CpuCached);
        // The original builds, but does not use, this address here.
        GPUMemAddrBase area_addr(mSmaaAreaTextureMemBlock, 0);
        detail::SMAAResTextureGenerator::setupAreaTexture(
            mSmaaAreaTextureData, GPUMemAddrBase(mSmaaAreaTextureMemBlock, 0).getVoidAddr(),
            mSmaaAreaTextureMemBlock.getMemoryBufferSize(), heap);
    }

    {
        mSmaaSearchTextureMemBlock.allocBuffer_(
            detail::SMAAResTextureGenerator::getSearchTextureImageByteSize(), heap, 0x2000,
            MemoryAttribute::CpuCached);
        // The original builds, but does not use, this address here.
        GPUMemAddrBase search_addr(mSmaaSearchTextureMemBlock, 0);
        detail::SMAAResTextureGenerator::setupSearchTexture(
            mSmaaSearchTextureData, GPUMemAddrBase(mSmaaSearchTextureMemBlock, 0).getVoidAddr(),
            mSmaaSearchTextureMemBlock.getMemoryBufferSize(), heap);
    }

    mSmaaAreaTextureSampler.applyTextureData(mSmaaAreaTextureData);
    mSmaaSearchTextureSampler.applyTextureData(mSmaaSearchTextureData);

    // The search texture is sampled without filtering and has no mip levels.
    mSmaaSearchTextureSampler.mSamplerObject.mMagFilter = 0;
    mSmaaSearchTextureSampler.mSamplerObject.mMinFilter = 0;
    mSmaaSearchTextureSampler.mSamplerObject.mMipFilter = 0;
    mSmaaSearchTextureSampler.setDirtyFlag(4);

    mSmaaAreaTextureSampler.update();
    mSmaaSearchTextureSampler.update();
}

void FilterAA::draw(DrawContext* draw_context, u32 context_index, const RenderBuffer& render_buffer,
                    const sead::Viewport& viewport, const TextureSampler* color_sampler,
                    const TextureSampler* depth_sampler, bool use_normalized_linear_depth,
                    const TextureSampler* normal_sampler) const {
    DrawArg arg;
    arg.mRenderBuffer = &render_buffer;
    arg.mViewport = &viewport;
    arg.mColorSampler = color_sampler;
    arg.mDepthSampler = depth_sampler;
    arg.mUseNormalizedLinearDepth = use_normalized_linear_depth;
    arg.mNormalSampler = normal_sampler;
    arg.mEnableTemporalAA = false;
    arg.mLuminanceTextureData = nullptr;
    arg.mSmaaReprojectionTextureData = nullptr;
    arg.mSmaaReprojectionValue = 1.0f;

    draw(draw_context, context_index, arg);
}

void FilterAA::draw_(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const {
    Context& context = mContexts[context_index];
    context.mGraphicsContext.setDepthTestEnable(false);
    context.mGraphicsContext.setDepthWriteEnable(false);
    mContexts[context_index].mGraphicsContext.apply(draw_context);

    if (mEnable.ref() && mContexts[context_index].mIsEnable && mAlphaRatio > 0.0f) {
        switch (mAntialiasType.ref()) {
        case 0:
            FXAA(draw_context, context_index, arg);
            break;
        case 1:
            ReduceAA(draw_context, context_index, arg);
            break;
        case 2:
            SMAA(draw_context, context_index, arg);
            break;
        case 3: {
            CallbackArg callback_arg;
            callback_arg.mFilterAA = this;
            callback_arg.mDrawContext = draw_context;
            callback_arg.mContextIndex = context_index;
            callback_arg.mRenderBuffer = arg.mRenderBuffer;
            callback_arg.mViewport = arg.mViewport;
            callback_arg.mColorSampler = arg.mColorSampler;
            callback_arg.mDepthSampler = arg.mDepthSampler;
            callback_arg.mNormalSampler = arg.mNormalSampler;
            callback_arg.mUseNormalizedLinearDepth = arg.mUseNormalizedLinearDepth;
            mpCallback->invoke(callback_arg);
            break;
        }
        default:
            break;
        }
    } else {
        utl::ImageFilter2D::drawTexture(draw_context, *arg.mColorSampler, *arg.mViewport,
                                        sead::Vector2f::ones, sead::Vector2f::zero);
    }

    arg.mRenderBuffer->getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

FilterAA::Context::History* FilterAA::prepareHistoryBuffer_(u32 context_index, u32 history_index,
                                                            TextureFormat format,
                                                            const sead::Vector2f& size) const {
    Context& context = mContexts[context_index];
    Context::History& history = context.getHistory_(history_index);

    if (static_cast<f32>(sead::Mathu::max(static_cast<u32>(history.mTextureData.getWidth()), 1u)) !=
            size.x ||
        static_cast<f32>(static_cast<u32>(
            sead::Mathi::max(history.mTextureData.getMinHeight_(),
                             static_cast<s32>(history.mTextureData.getHeight())))) != size.y) {
        history.mTextureData.initialize_(TextureType::cTextureType_2D, format,
                                         static_cast<u32>(size.x), static_cast<u32>(size.y), 1, 1,
                                         static_cast<TextureAttribute>(0),
                                         static_cast<MultiSampleType>(0), true);
        TextureDataAccessor* texture = static_cast<TextureDataAccessor*>(&history.mTextureData);
        texture->mSurface.calcSizeAndAlignment();
        history.mTextureData.setImagePtr(GPUMemAddrBase(history.mMemBlock, 0).getVoidAddr(), 0);
        history.mTextureSampler.applyTextureData(history.mTextureData);
    }

    history.mIsValid = true;
    return &history;
}

// NON_MATCHING: code generation only. The same history buffer, render target, sampler, viewport
// and draw call are set up in the same order; the difference is that this compiler merges the two
// stores of the virtual size into one wide store and issues the colour target store after the
// physical area stores, so the function is one store shorter than the original.
void FilterAA::draw(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const {
    Context& context = mContexts[context_index];

    if (!arg.mEnableTemporalAA) {
        draw_(draw_context, context_index, arg);
        return;
    }

    sead::Vector2f output_size;
    arg.mViewport->getOnFrameBufferSize(&output_size, *arg.mRenderBuffer);

    // SMAA does not blend with the history buffer.
    Context::History* history = nullptr;
    if (mAntialiasType.ref() != 2) {
        history = prepareHistoryBuffer_(
            context_index, 0, arg.mRenderBuffer->getRenderTargetColor(0)->getTextureFormat(),
            output_size);
    }

    // The reprojection of the pass reads the history buffer through the normal sampler.
    DrawArg draw_arg = arg;
    draw_arg.mNormalSampler = &history->mTextureSampler;
    draw_(draw_context, context_index, draw_arg);

    if (history != nullptr) {
        // The result is copied into the history buffer for the next frame.
        context.mRenderTargetColor.applyTextureData(history->mTextureData);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        const f32 width = output_size.x;
        const f32 height = output_size.y;
        context.mRenderBuffer.setVirtualSize(output_size);
        context.mRenderBuffer.setPhysicalArea(sead::BoundBox2f(0.0f, 0.0f, width, height));
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mRenderBuffer.bind(draw_context);

        context.mTextureSampler0.applyTextureData(*arg.mRenderBuffer->getRenderTargetColor(0));

        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);

        // The history buffer covers the whole view, so the viewport origin is undone.
        const sead::Vector2f offset(-arg.mViewport->getMin().x, -arg.mViewport->getMin().y);
        utl::ImageFilter2D::drawTexture(draw_context, context.mTextureSampler0, viewport,
                                        sead::Vector2f::ones, offset);

        context.mRenderTargetColor.invalidateGPUCache(draw_context);
    }
}

// NON_MATCHING: code generation only. The same reduced texture is allocated and freed, the same
// render target, render buffer, viewports and scissor are set up, the same program, uniform and
// samplers are used and the same two draws are issued in the same order. Only the register
// allocation and the instruction scheduling differ: the original keeps the fields of the draw
// arguments in callee-saved registers where this compiler keeps the draw argument object itself,
// and it computes the reciprocal of the colour width before measuring the height of the colour
// where this compiler computes both reciprocals afterwards.
void FilterAA::ReduceAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const {
    Context& context = mContexts[context_index];

    sead::Vector2f output_size;
    arg.mViewport->getOnFrameBufferSize(&output_size, *arg.mRenderBuffer);

    // The reduced texture, its viewport and the render buffer of the pass are half the size of the
    // output.
    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();
    TextureData* texture = allocator->alloc(
        draw_context, sead::SafeString("reduce"), TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm,
        static_cast<u32>(output_size.x * 0.5f), static_cast<u32>(output_size.y * 0.5f), 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    context.mTextureSampler0.applyTextureData(*texture);
    context.mRenderTargetColor.applyTextureData(*texture);
    context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    context.mRenderBuffer.setVirtualSize(
        sead::Vector2f(output_size.x * 0.5f, output_size.y * 0.5f));
    context.mRenderBuffer.setPhysicalArea(
        sead::BoundBox2f(0.0f, 0.0f, output_size.x * 0.5f, output_size.y * 0.5f));
    context.mRenderBuffer.bind(draw_context);

    // The colour is scaled into the reduced texture first.
    {
        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);
        utl::ImageFilter2D::drawTexture(draw_context, *arg.mColorSampler, *arg.mViewport,
                                        sead::Vector2f::ones, sead::Vector2f::zero);
    }
    context.mRenderTargetColor.invalidateGPUCache(draw_context);

    // The reduce program blends the reduced texture with the colour into the output buffer of the
    // caller, which keeps the resolution of the output.
    if (mBindAllTargets)
        arg.mRenderBuffer->bind_(draw_context, 0xff);
    else
        arg.mRenderBuffer->bind(draw_context);
    sead::Viewport viewport(context.mRenderBuffer);
    viewport.applyViewport(draw_context, *arg.mRenderBuffer);
    arg.mViewport->applyScissor(draw_context, *arg.mRenderBuffer);

    // The shader offsets its samples with the reciprocal of the colour texture size.
    const TextureData& color_texture = arg.mColorSampler->getTextureData();
    const u32 src_width = sead::Mathu::max(static_cast<u32>(color_texture.getWidth()), 1u);
    const u32 src_height = static_cast<u32>(sead::Mathi::max(
        color_texture.getMinHeight_(), static_cast<s32>(color_texture.getHeight())));
    const sead::Vector2f texel_size(1.0f / static_cast<f32>(src_width),
                                    1.0f / static_cast<f32>(src_height));

    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(77);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(0);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &texel_size);

    arg.mColorSampler->activate(draw_context, program->getSamplerLocation(0), -1, false);
    context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(1), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                      utl::PrimitiveShape::DrawType::Solid));

    allocator->free(texture);
}

// NON_MATCHING: code generation only. Every pass runs with the same target, uniforms, samplers and
// draw call as the original. The difference is that sead::Matrix44CalcCommon::multiply is not
// inlined by this compiler while the original inlines it, the uniform values the reprojection and
// the plain pass share are set once instead of once per branch, and the register allocation, the
// stack layout and the order the local objects are destroyed in differ.
void FilterAA::FXAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const {
    if (mAlphaRatio <= 0.0f) {
        utl::ImageFilter2D::drawTexture(draw_context, *arg.mColorSampler, *arg.mViewport,
                                        sead::Vector2f::ones, sead::Vector2f::zero);
        return;
    }

    Context& context = mContexts[context_index];

    const bool reprojection =
        arg.mDepthSampler != nullptr && arg.mNormalSampler != nullptr && mFxaaReprojection.ref();

    const TextureData& color_texture = arg.mColorSampler->getTextureData();
    const u32 src_width = sead::Mathu::max(static_cast<u32>(color_texture.getWidth()), 1u);
    const u32 src_height = static_cast<u32>(sead::Mathi::max(
        color_texture.getMinHeight_(), static_cast<s32>(color_texture.getHeight())));

    sead::Vector2f output_size;
    arg.mViewport->getOnFrameBufferSize(&output_size, *arg.mRenderBuffer);
    output_size.x = static_cast<f32>(static_cast<u32>(output_size.x));
    output_size.y = static_cast<f32>(static_cast<u32>(output_size.y));

    // When the output is smaller than the input the effect is rendered into a temporary target at
    // the input resolution and scaled back afterwards. The temporary target needs its own render
    // buffer, which is only created when the output buffer has no depth target to share (or the
    // depth test is disabled entirely).
    const bool need_temp_target =
        mAllowTemporaryTarget &&
        (static_cast<s32>(output_size.x) != static_cast<s32>(src_width) ||
         static_cast<s32>(output_size.y) != static_cast<s32>(src_height)) &&
        (mDepthMaskFunc.ref() == 7 || arg.mRenderBuffer->getRenderTargetDepth() == nullptr);

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    RenderTargetColor temp_target_color;
    RenderBuffer temp_render_buffer;
    sead::Viewport temp_viewport;
    TextureData* temp_target_texture = nullptr;
    const RenderBuffer* target_render_buffer = arg.mRenderBuffer;
    const sead::Viewport* target_viewport = arg.mViewport;
    sead::Vector2f work_size = output_size;

    if (need_temp_target) {
        work_size = sead::Vector2f(static_cast<f32>(src_width), static_cast<f32>(src_height));
        temp_target_texture = allocator->alloc(
            draw_context, sead::SafeString("temp_target"),
            arg.mRenderBuffer->getRenderTargetColor(0)->getTextureFormat(), src_width, src_height,
            1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        temp_target_color.applyTextureData(*temp_target_texture);
        temp_render_buffer.setRenderTargetColorNullAll();
        temp_render_buffer.setRenderTargetDepth(nullptr);
        temp_render_buffer.setVirtualSize(work_size);
        temp_render_buffer.setPhysicalArea(0.0f, 0.0f, work_size.x, work_size.y);
        temp_viewport.set(0.0f, 0.0f, work_size.x, work_size.y);
        temp_render_buffer.setRenderTargetColor(0, &temp_target_color);
        target_render_buffer = &temp_render_buffer;
        target_viewport = &temp_viewport;
    }

    // The uniforms are normalized with the resolution the FXAA pass runs at.
    const f32 inv_width = 1.0f / work_size.x;
    const f32 inv_height = 1.0f / work_size.y;
    const sead::Vector4f texel_size(inv_width, inv_height, inv_width * 0.5f, inv_height * 0.5f);
    const sead::Vector4f texel_step(inv_width * 0.5f, inv_height * 0.5f, inv_width * 0.15f,
                                    inv_height * 0.15f);
    const sead::Vector4f luminance(mLuminanceWeight.x, mLuminanceWeight.y, mLuminanceWeight.z,
                                   0.0f);

    f32 edge_scale = 1.0f;
    f32 subpix_scale = 1.0f;
    const u32 detect_quality = static_cast<u32>(mFxaaDetectEdgeQuality.ref());
    if (detect_quality < 3) {
        edge_scale = cFxaaEdgeScale[detect_quality];
        subpix_scale = cFxaaSubpixScale[detect_quality];
    }
    const f32 fetch_scale = static_cast<u32>(mFxaaFetchTextureQuality.ref()) > 4 ? 1.5f : 1.0f;
    const sead::Vector4f edge_params(edge_scale * fetch_scale, subpix_scale * fetch_scale, 1.0f,
                                     1.0f);
    const sead::Vector4f span_params(mSubpixParam.ref(), mMaxSpan.ref(),
                                     1.0f / (mSpanMultiply.ref() * 8.0f),
                                     mSpanMinimum.ref() * 0.1f);
    const f32 alpha_out = 1.0f - mAlphaRatio;
    const f32 gamma = mBindAllTargets ? cSRGBGamma : 1.0f;

    u32 fetch = static_cast<u32>(mFxaaFetchTextureQuality.ref());
    if (fetch >= 7)
        fetch = 0;
    u32 debug_no = static_cast<u32>(mDebugNo) - 1;
    if (debug_no >= 3)
        debug_no = 0;

    // The colour is copied into a sampler the FXAA program reads.
    context.mTextureSampler0.applyTextureData(color_texture);

    // The luminance map the pass can work on: the caller may provide one, otherwise it is
    // rendered into a texture first.
    TextureData* allocated_luminance_texture = nullptr;
    if (mUseLuminanceMap) {
        const TextureData* luminance_texture = arg.mLuminanceTextureData;
        if (luminance_texture == nullptr) {
            allocated_luminance_texture = allocator->alloc(
                draw_context, sead::SafeString("luma"), TextureFormat::cTextureFormat_R8_uNorm,
                static_cast<u32>(work_size.x), static_cast<u32>(work_size.y), 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(mAllocateType), true,
                false);
            luminance_texture = allocated_luminance_texture;
            context.mRenderTargetColor.applyTextureData(*luminance_texture);
            context.mRenderBuffer.setRenderTargetColorNullAll();
            context.mRenderBuffer.setRenderTargetDepth(nullptr);
            context.mRenderBuffer.setVirtualSize(work_size);
            context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, work_size.x, work_size.y);
            context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
            context.mRenderBuffer.bind(draw_context);
            sead::Viewport luma_viewport(context.mRenderBuffer);
            luma_viewport.apply(draw_context, context.mRenderBuffer);
            drawLuminanceMap_(draw_context, &context.mTextureSampler0, work_size,
                              static_cast<u32>(work_size.x), mFxaaFetchTextureQuality.ref(), false,
                              edge_params, span_params);
            context.mRenderTargetColor.invalidateGPUCache(draw_context);
        }
        context.mTextureSampler1.applyTextureData(*luminance_texture);
    }

    if (mBindAllTargets)
        target_render_buffer->bind_(draw_context, 0xff);
    else
        target_render_buffer->bind(draw_context);
    target_viewport->apply(draw_context, *target_render_buffer);

    f32 depth_reference = 0.0f;
    if (mDepthMaskFunc.ref() != 7 && target_render_buffer->getRenderTargetDepth() != nullptr) {
        if (mDepthMaskFunc.ref() <= 6)
            context.mGraphicsContext.setDepthFunc(
                static_cast<sead::Graphics::DepthFunc>(mDepthMaskFunc.ref() + 1));
        context.mGraphicsContext.setDepthTestEnable(true);
        context.mGraphicsContext.apply(draw_context);
        depth_reference = mDepthMaskReference.ref();
    }

    const u32 fxaa_type = mUseLuminanceMap ? 1 : 0;
    const u32 alpha_out_type = mAlphaRatio != 1.0f ? 1 : 0;

    ShaderProgram* program;
    if (mDebugNo != 0) {
        program = mFxaaDebugPrograms[fxaa_type][fetch][debug_no];
    } else if (reprojection) {
        const u32 normalized_depth = arg.mUseNormalizedLinearDepth ? 1 : 0;
        program = mFxaaReprojectionPrograms[fxaa_type][normalized_depth][alpha_out_type][fetch];
    } else {
        program = mFxaaPrograms[fxaa_type][alpha_out_type][fetch];
    }

    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &texel_size);
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &texel_step);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &luminance);
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &edge_params);
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &span_params);

    sead::Matrix44f reprojection_matrix = sead::Matrix44f::ident;
    sead::Vector4f reprojection_row(0.0f, 0.0f, 0.0f, 0.0f);
    sead::Vector4f projection_view_row(0.0f, 0.0f, 0.0f, 0.0f);
    sead::Vector4f reprojection_size(0.0f, 0.0f, 0.0f, 0.0f);

    if (reprojection) {
        sead::Matrix44f projection_view;
        sead::Matrix44CalcCommon<float>::multiply(projection_view, context.mProjectionMatrix,
                                                  sead::Matrix44f(context.mViewMatrix));
        sead::Matrix44f inverse_projection_view;
        sead::Matrix44CalcCommon<float>::inverse(inverse_projection_view, projection_view);
        sead::Matrix44f prev_projection_view;
        sead::Matrix44CalcCommon<float>::multiply(prev_projection_view,
                                                  context.mPrevProjectionMatrix,
                                                  sead::Matrix44f(context.mPrevViewMatrix));
        sead::Matrix44f prev_texture_projection;
        sead::Matrix44CalcCommon<float>::multiply(prev_texture_projection, cClipToTextureMatrix,
                                                  prev_projection_view);
        sead::Matrix44CalcCommon<float>::multiply(reprojection_matrix, prev_texture_projection,
                                                  inverse_projection_view);

        reprojection_row = inverse_projection_view.getRow(0);
        reprojection_row.x = gamma;
        projection_view_row = projection_view.getRow(0);

        const TextureData& normal_texture = arg.mNormalSampler->getTextureData();
        const u32 normal_width = sead::Mathu::max(static_cast<u32>(normal_texture.getWidth()), 1u);
        const u32 normal_height = static_cast<u32>(sead::Mathi::max(
            normal_texture.getMinHeight_(), static_cast<s32>(normal_texture.getHeight())));
        const f32 move_limit = mFxaaReprojectionMoveLimit.ref();
        const f32 move_scale = cSqrt2 / move_limit;
        reprojection_size =
            sead::Vector4f(static_cast<f32>(normal_width), static_cast<f32>(normal_height),
                           static_cast<f32>(normal_width) * move_scale,
                           static_cast<f32>(normal_height) * move_scale);
    }

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &alpha_out);
    uniform = program->getUniform(7);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &gamma);

    if (reprojection) {
        uniform = program->getUniform(8);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 16, &reprojection_matrix);
        uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &reprojection_size);
        uniform = program->getUniform(9);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &reprojection_row);
        uniform = program->getUniform(10);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &projection_view_row);
        uniform = program->getUniform(11);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &depth_reference);

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
        context.mTextureSampler1.activate(draw_context, program->getSamplerLocation(1), -1, false);
        arg.mNormalSampler->activate(draw_context, program->getSamplerLocation(4), -1, false);
        arg.mDepthSampler->activate(draw_context, program->getSamplerLocation(3), -1, false);
    } else {
        uniform = program->getUniform(11);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &depth_reference);

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(0), -1, false);
        if (mUseLuminanceMap)
            context.mTextureSampler1.activate(draw_context, program->getSamplerLocation(1), -1,
                                              false);
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, getQuadTriangleIndexStream());

    if (allocated_luminance_texture != nullptr)
        allocator->free(allocated_luminance_texture);

    // Scale the temporary target back into the output buffer.
    if (target_render_buffer != arg.mRenderBuffer) {
        TextureSampler sampler;
        if (mBindAllTargets)
            arg.mRenderBuffer->bind_(draw_context, 0xff);
        else
            arg.mRenderBuffer->bind(draw_context);
        arg.mViewport->apply(draw_context, *arg.mRenderBuffer);
        sampler.applyTextureData(*temp_target_texture);
        utl::ImageFilter2D::drawTextureQuadTriangle(draw_context, sampler);
        allocator->free(temp_target_texture);
    }
}

// NON_MATCHING: code generation only. The same program, uniform, sampler, vertex attribute and
// index stream are used and the same values are written to the uniforms. The difference is the
// instruction scheduling of the reciprocal computations and of the luminance components, and the
// way the compiler groups the components of the texel vectors when it writes them to the stack,
// which leaves this function three instructions shorter than the original.
void FilterAA::drawLuminanceMap_(DrawContext* draw_context, const TextureSampler* color_sampler,
                                 const sead::Vector2f& size, u32 width, u32 fetch_quality,
                                 bool use_full_kernel, const sead::Vector4f& edge_params,
                                 const sead::Vector4f& span_params) const {
    // The luminance pass never writes depth, so the depth reference it is given stays zero.
    f32 depth_reference;
    // The uniforms are normalized with the resolution the luminance map is rendered at.
    const f32 inv_width = 1.0f / size.x;
    const f32 inv_height = 1.0f / size.y;
    const sead::Vector4f texel_size(inv_width, inv_height, inv_width * 0.5f, inv_height * 0.5f);
    const sead::Vector4f texel_step(inv_width * 0.5f, inv_height * 0.5f, inv_width * 0.15f,
                                    inv_height * 0.15f);
    const sead::Vector4f luminance(mLuminanceWeight.x, mLuminanceWeight.y, mLuminanceWeight.z,
                                   0.0f);

    // A fetch quality of 5 and up reads the full filter kernel instead of a single texel.
    ShaderProgram* program = mFxaaLumaPrograms[fetch_quality > 4 || use_full_kernel];
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(1);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &texel_size);
    uniform = program->getUniform(2);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &texel_step);
    uniform = program->getUniform(3);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &luminance);
    uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &edge_params);
    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &span_params);
    depth_reference = 0.0f;
    uniform = program->getUniform(11);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &depth_reference);

    color_sampler->activate(draw_context, program->getSamplerLocation(0), -1, false);

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
    drawIndexStream(draw_context, getQuadTriangleIndexStream());
}

// NON_MATCHING: code generation only. The same textures are allocated with the same names and
// formats, cleared and freed in the same order and every pass reads the same program, samplers,
// images and uniform values and dispatches the same group counts. Only the register allocation and
// the stack layout differ: the callee-saved registers hold other values, the variation, the context
// index (as a 32-bit value here instead of a 64-bit one) and the pass flags are spilled to other
// slots, which leaves the frame 0x30 bytes smaller, the components of the colour size are stored
// into their vector after the height is measured instead of before it, the format of the colour
// target is loaded at the temporary screen instead of before the variation branch, and the width
// argument of drawLuminanceMap_ is materialized here (the pass never reads it, but the original
// build had drawLuminanceMap_ in the same translation unit and dropped the move).
void FilterAA::SMAA(DrawContext* draw_context, u32 context_index, const DrawArg& arg) const {
    if (mAlphaRatio <= 0.0f) {
        utl::ImageFilter2D::drawTexture(draw_context, *arg.mColorSampler, *arg.mViewport,
                                        sead::Vector2f::ones, sead::Vector2f::zero);
        return;
    }

    Context& context = mContexts[context_index];

    const TextureData& color_texture = arg.mColorSampler->getTextureData();
    const u32 src_width = sead::Mathu::max(static_cast<u32>(color_texture.getWidth()), 1u);
    const u32 src_height = static_cast<u32>(sead::Mathi::max(
        color_texture.getMinHeight_(), static_cast<s32>(color_texture.getHeight())));
    const f32 src_width_f = static_cast<f32>(src_width);
    const f32 src_height_f = static_cast<f32>(src_height);
    const sead::Vector2f src_size(src_width_f, src_height_f);

    sead::Vector2f output_size;
    arg.mViewport->getOnFrameBufferSize(&output_size, *arg.mRenderBuffer);
    output_size.x = static_cast<f32>(static_cast<u32>(output_size.x));
    output_size.y = static_cast<f32>(static_cast<u32>(output_size.y));

    // Every pass that works on an intermediate texture renders at the resolution of the colour.
    // The viewport of the output resolution is built as well but not read: the temporary screen
    // and the history buffer both keep the resolution of the colour.
    const sead::Viewport src_viewport(0.0f, 0.0f, src_width_f, src_height_f);
    const sead::Viewport output_viewport(0.0f, 0.0f, output_size.x, output_size.y);

    const s32 variation = mSmaaVariation.ref();

    // The passes either use the compute storage block, the compute utility pass, or neither.
    const bool use_compute_storage = mSmaaUseComputeStorage;
    const bool use_compute_utility = mSmaaUseComputeUtility;

    // The depth based edge detection renders into the depth target of the context, so it can only
    // run while the compute storage block of the passes is not in use.
    const bool use_depth_edge = !use_compute_storage && mSmaaEnableDepthEdge;
    const bool discardable_edge = use_depth_edge && mSmaaDiscardableEdge;

    // The values the passes read from the context's SMAA uniform block, in the order
    // initialize() declares the block with.

    // The size of the colour and its reciprocal.
    const sead::Vector4f texel_size(src_width_f, src_height_f, 1.0f / src_width_f,
                                    1.0f / src_height_f);

    // The line detection threshold and the local contrast adaptation.
    f32 line_detect_threshold = mSmaaLineDetectThreshold.ref();
    f32 line_detect_local_adopt = mSmaaLineDetectLocalAdopt.ref();
    const u32 line_detect_quality = static_cast<u32>(mSmaaLineDetectQuality.ref());
    if (line_detect_quality < 3) {
        line_detect_threshold = cSmaaLineDetectThreshold[line_detect_quality];
        line_detect_local_adopt = cSmaaLineDetectLocalAdopt[line_detect_quality];
    }
    const sead::Vector4f line_detect(line_detect_threshold, line_detect_local_adopt, 0.0f, 0.0f);

    // Read by the weight calculation.
    const sead::Vector4f area_param(0.75f, 0.0f, 0.0f, 0.0f);

    // Read by the weight calculation; the variation selects the scale of the subsample offsets,
    // which is 1.0f or, when the context flag is set, 2.0f.
    sead::Vector4f offset_param(0.0f, 0.0f, 0.0f, 0.0f);
    if (variation == 1) {
        const f32 scale = (context.mFlags & 1) ? 2.0f : 1.0f;
        offset_param = sead::Vector4f(scale, scale, scale, 0.0f);
    }

    // Read by the resolve: the reprojection value of the draw arguments and its reciprocal.
    const sead::Vector4f reprojection_param(arg.mSmaaReprojectionValue,
                                            1.0f / arg.mSmaaReprojectionValue, 0.0f, 0.0f);

    // Read by the compose and the resolve; the third value is the velocity penalty scale.
    const sead::Vector4f blend_param(0.001f, 0.0f, mSmaaVelocityPenaltyScale.ref(), 0.0f);

    // Every compute pass writes its uniform values into the next view of the context's block.
    if (use_compute_storage || use_compute_utility) {
        UniformBlock& block = context.mUniformBlock;
        // A block always has at least one view, so the modulo cannot divide by zero.
        block.mViewIndex = static_cast<u8>((block.mViewIndex + 1) % block.mNumViews);
        block.mGpuAddr = block.mMemAddr.getAlignmentAddress() +
                         block.mViewStride * block.mViewIndex * block.mStride;

        block.setData_(block.mGpuAddr, 0, &texel_size, 0, 1);
        block.setData_(block.mGpuAddr, 1, &line_detect, 0, 1);
        block.setData_(block.mGpuAddr, 2, &area_param, 0, 1);
        block.setData_(block.mGpuAddr, 3, &offset_param, 0, 1);
        block.setData_(block.mGpuAddr, 4, &reprojection_param, 0, 1);
        block.setData_(block.mGpuAddr, 5, &blend_param, 0, 1);

        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewIndex * block.mViewStride * block.mStride);
        addr.flushCPUCache(block.mSize);
    }

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    // The luminance map is either given by the caller or rendered from the colour first.
    TextureData* allocated_luminance = nullptr;
    const TextureData* luminance_texture = arg.mLuminanceTextureData;
    if (luminance_texture == nullptr) {
        allocated_luminance = allocator->alloc(
            draw_context, sead::SafeString("luma"), TextureFormat::cTextureFormat_R8_uNorm,
            src_width, src_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(mAllocateType), true, false);
        luminance_texture = allocated_luminance;

        context.mTextureSampler0.applyTextureData(color_texture);
        context.mRenderTargetColor.applyTextureData(*allocated_luminance);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setVirtualSize(src_size);
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mRenderBuffer.setPhysicalArea(
            sead::BoundBox2f(0.0f, 0.0f, src_width_f, src_height_f));
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);
        graphics_context.apply(draw_context);

        f32 edge_scale = 1.0f;
        f32 subpix_scale = 1.0f;
        const u32 detect_quality = static_cast<u32>(mSmaaDetectEdgeQuality.ref());
        if (detect_quality < 3) {
            edge_scale = cFxaaEdgeScale[detect_quality];
            subpix_scale = cFxaaSubpixScale[detect_quality];
        }
        const sead::Vector4f edge_params(edge_scale * 1.5f, subpix_scale * 1.5f, 1.0f, 1.0f);
        const sead::Vector4f span_params(mSubpixParam.ref(), mMaxSpan.ref(),
                                         1.0f / (mSpanMultiply.ref() * 8.0f),
                                         mSpanMinimum.ref() * 0.1f);
        drawLuminanceMap_(draw_context, &context.mTextureSampler0, src_size, src_width, 5, true,
                          edge_params, span_params);
    }

    // The depth based edge detection renders the depth into the depth target of the context and,
    // when the edges can be discarded, the lines into a texture of their own.
    TextureData* stencil_depth = nullptr;
    TextureData* line_map = nullptr;
    if (use_depth_edge) {
        stencil_depth = allocator->alloc(
            draw_context, sead::SafeString("stencilDepth"), TextureFormat::cTextureFormat_Depth_32,
            src_width, src_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        context.mRenderTargetDepth.applyTextureData(*stencil_depth);

        if (discardable_edge) {
            line_map = allocator->alloc(
                draw_context, sead::SafeString("lineMap"),
                TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, src_width, src_height, 1, nullptr,
                static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

            context.mRenderBuffer.setRenderTargetColorNullAll();
            context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
            context.mRenderBuffer.setRenderTargetDepth(&context.mRenderTargetDepth);
            context.mRenderBuffer.setPhysicalArea(src_viewport);
            context.mRenderBuffer.setVirtualSize(
                sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
            context.mRenderTargetColor.applyTextureData(*line_map);
            context.mRenderBuffer.bind(draw_context);

            sead::Viewport viewport(context.mRenderBuffer);
            context.mRenderBuffer.fastClear(
                draw_context, 0, sead::FrameBuffer::cColor | sead::FrameBuffer::cDepth,
                sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0, viewport, true);
            context.mRenderBuffer.invalidateGPUCache(draw_context);
            context.mRenderTargetColor.invalidateGPUCache(draw_context);
            context.mRenderTargetDepth.invalidateGPUCache(draw_context);
            context.mRenderBuffer.setRenderTargetColorNullAll();
            context.mRenderBuffer.setRenderTargetDepth(nullptr);
        }
    }

    // The compute passes keep the lines and the positions of their edges in two storage textures.
    TextureData* edge_storage = nullptr;
    if (use_compute_storage) {
        // The edge storage is 1024 texels wide and holds one texel per pixel of the colour, so its
        // height is the number of rows that takes, rounded up to 64.
        const u32 num_pixels = src_width * src_height;
        const u32 edge_storage_height = sead::Mathu::roundUpPow2((num_pixels + 1023) / 1024, 64);

        line_map = allocator->alloc(
            draw_context, sead::SafeString("lineMap"),
            TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, src_width, src_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
        edge_storage = allocator->alloc(
            draw_context, sead::SafeString("edgeStorage"),
            mSmaaEncodePosStorage ? TextureFormat::cTextureFormat_R16_G16_uNorm :
                                    TextureFormat::cTextureFormat_R16_G16_sInt,
            1024, edge_storage_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

        // The dummy image is the target that is cleared, so the render buffer takes its size. The
        // edge storage has no pass that renders into it, so its box is only built next to it.
        const sead::Vector2f dummy_size = calcTextureSize(context.mDummyTextureData);
        const sead::Viewport dummy_viewport(0.0f, 0.0f, dummy_size.x, dummy_size.y);
        const sead::Vector2f edge_storage_size = calcTextureSize(*edge_storage);
        const sead::Viewport edge_storage_viewport(0.0f, 0.0f, edge_storage_size.x,
                                                   edge_storage_size.y);

        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setPhysicalArea(dummy_viewport);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(dummy_viewport.getSizeX(), dummy_viewport.getSizeY()));
        context.mRenderTargetColor.applyTextureData(context.mDummyTextureData);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        context.mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor,
                                        sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0, viewport,
                                        true);
        context.mRenderBuffer.invalidateGPUCache(draw_context);
        context.mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (line_map == nullptr) {
        line_map = allocator->alloc(
            draw_context, sead::SafeString("lineMap"), TextureFormat::cTextureFormat_R8_G8_uNorm,
            src_width, src_height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    }

    // The line detection: the compute variation writes the line map and the edge storage with
    // images, the fragment variation draws the lines with a full screen pass.
    if (use_compute_storage) {
        TextureImage line_map_image(0, 0);
        TextureImage dummy_image(0, 0);
        TextureImage edge_storage_image(0, 0);

        context.mRenderTargetColor.applyTextureData(*line_map);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setPhysicalArea(src_viewport);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport line_map_viewport(context.mRenderBuffer);
        context.mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor,
                                        sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0,
                                        line_map_viewport, true);
        context.mRenderTargetColor.invalidateGPUCache(draw_context);

        context.mTextureSampler0.applyTextureData(*luminance_texture);

        ShaderProgram* program = mSmaaCLineDetectionPrograms[mSmaaEncodePosStorage ? 1 : 0];
        program->activate(draw_context, true);

        line_map_image.applyTextureData(*line_map);
        dummy_image.applyTextureData(context.mDummyTextureData);
        edge_storage_image.applyTextureData(*edge_storage);
        line_map_image.activate(draw_context, program->getImageLocation(0));
        dummy_image.activate(draw_context, program->getImageLocation(1));
        edge_storage_image.activate(draw_context, program->getImageLocation(2));

        bindUniformBlock(draw_context, context.mUniformBlock, program->getUniformBlockLocation(0));

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(3), -1, false);
        program->dispatchCompute(draw_context,
                                 sead::Mathf::ceil(src_width_f / cSmaaThreadGroupSize.x),
                                 sead::Mathf::ceil(src_height_f / cSmaaThreadGroupSize.y), 1);

        line_map_image.invalidateGPUWriteCache(draw_context);
        dummy_image.invalidateGPUWriteCache(draw_context);
        edge_storage_image.invalidateGPUWriteCache(draw_context);

        // The second utility pass reads the storage block the line detection filled.
        if (mSmaaUseCompute) {
            program = mSmaaCUtilityPrograms[1];
            program->activate(draw_context, true);

            dummy_image.applyTextureData(context.mDummyTextureData);
            dummy_image.activate(draw_context, program->getImageLocation(1));

            bindUniformBlock(draw_context, context.mShaderStorageBlock,
                             program->getShaderStorageBlockLocation(0));

            program->dispatchCompute(draw_context, 1, 1, 1);
            context.mShaderStorageBlock.invalidateGPUCache(draw_context, 0);
        }
    } else {
        context.mTextureSampler0.applyTextureData(*luminance_texture);

        context.mRenderTargetColor.applyTextureData(*line_map);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setPhysicalArea(src_viewport);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        if (use_depth_edge)
            context.mRenderBuffer.setRenderTargetDepth(&context.mRenderTargetDepth);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);

        ShaderProgram* program =
            mSmaaLineDetectionPrograms[discardable_edge ? 1 : 0]
                                      [use_depth_edge && !discardable_edge ? 1 : 0];
        program->activate(draw_context, true);

        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &texel_size);
        uniform = program->getUniform(1);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &line_detect);

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(3), -1, false);

        sead::GraphicsContext edge_context;
        edge_context.setDepthTestEnable(use_depth_edge);
        edge_context.setDepthWriteEnable(use_depth_edge);
        edge_context.setBlendEnable(0, false);
        edge_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS));
        edge_context.apply(draw_context);

        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, getQuadTriangleIndexStream());

        context.mRenderTargetColor.invalidateGPUCache(draw_context);
        if (use_depth_edge)
            context.mRenderTargetDepth.invalidateGPUCache(draw_context);
    }

    if (allocated_luminance != nullptr)
        allocator->free(allocated_luminance);

    // The weight calculation reads the line map together with the area and search textures.
    TextureData* weight_map = allocator->alloc(
        draw_context, sead::SafeString("weightMap"),
        TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, src_width, src_height, 1, nullptr,
        static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);

    if (use_compute_storage) {
        TextureImage weight_map_image(0, 0);
        TextureImage dummy_image(0, 0);
        TextureImage edge_storage_image(0, 0);

        context.mTextureSampler0.applyTextureData(*line_map);
        context.mRenderTargetColor.applyTextureData(*weight_map);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setPhysicalArea(src_viewport);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        context.mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor,
                                        sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0, viewport,
                                        true);
        context.mRenderTargetColor.invalidateGPUCache(draw_context);

        u32 quality = static_cast<u32>(mSmaaWeightCalcQuality.ref());
        if (quality >= 4)
            quality = 0;
        ShaderProgram* program = mSmaaCWeightCalculationPrograms[0][quality][mSmaaEncodePosStorage];
        program->activate(draw_context, true);

        weight_map_image.applyTextureData(*weight_map);
        dummy_image.applyTextureData(context.mDummyTextureData);
        edge_storage_image.applyTextureData(*edge_storage);
        weight_map_image.activate(draw_context, program->getImageLocation(0));
        dummy_image.activate(draw_context, program->getImageLocation(1));
        edge_storage_image.activate(draw_context, program->getImageLocation(2));

        bindUniformBlock(draw_context, context.mUniformBlock, program->getUniformBlockLocation(0));

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(4), -1, false);
        mSmaaSearchTextureSampler.activate(draw_context, program->getSamplerLocation(7), -1, false);
        mSmaaAreaTextureSampler.activate(draw_context, program->getSamplerLocation(6), -1, false);

        if (mSmaaUseCompute)
            program->dispatchComputeIndirect(draw_context, context.mShaderStorageBlock, 0, 0);
        else
            program->dispatchCompute(
                draw_context, sead::Mathf::ceil(static_cast<f32>(src_width * src_height) / 64.0f),
                1, 1);

        weight_map_image.invalidateGPUWriteCache(draw_context);
        dummy_image.invalidateGPUWriteCache(draw_context);
        edge_storage_image.invalidateGPUWriteCache(draw_context);
    } else {
        context.mTextureSampler0.applyTextureData(*line_map);
        context.mRenderTargetColor.applyTextureData(*weight_map);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setPhysicalArea(src_viewport);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        if (use_depth_edge)
            context.mRenderBuffer.setRenderTargetDepth(&context.mRenderTargetDepth);
        context.mRenderBuffer.bind(draw_context);

        sead::Viewport viewport(context.mRenderBuffer);
        viewport.apply(draw_context, context.mRenderBuffer);
        if (use_depth_edge) {
            sead::Viewport clear_viewport(context.mRenderBuffer);
            context.mRenderBuffer.fastClear(draw_context, 0, sead::FrameBuffer::cColor,
                                            sead::Color4f(0.0f, 0.0f, 0.0f, 0.0f), 1.0f, 0,
                                            clear_viewport, true);
            context.mRenderTargetColor.invalidateGPUCache(draw_context);
            viewport.apply(draw_context, context.mRenderBuffer);
        }

        u32 quality = static_cast<u32>(mSmaaWeightCalcQuality.ref());
        if (quality >= 4)
            quality = 0;
        ShaderProgram* program = mSmaaWeightCalculationPrograms[0][quality];
        program->activate(draw_context, true);

        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &texel_size);
        uniform = program->getUniform(2);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &area_param);
        uniform = program->getUniform(3);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &offset_param);

        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(4), -1, false);
        mSmaaSearchTextureSampler.activate(draw_context, program->getSamplerLocation(7), -1, false);
        mSmaaAreaTextureSampler.activate(draw_context, program->getSamplerLocation(6), -1, false);

        sead::GraphicsContext weight_context;
        weight_context.setDepthTestEnable(use_depth_edge);
        weight_context.setDepthWriteEnable(false);
        weight_context.setBlendEnable(0, false);
        weight_context.setDepthFunc(static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_EQUAL));
        weight_context.apply(draw_context);

        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, getQuadTriangleIndexStream());

        context.mRenderTargetColor.invalidateGPUCache(draw_context);
    }

    if (line_map != nullptr)
        allocator->free(line_map);
    if (stencil_depth != nullptr)
        allocator->free(stencil_depth);
    if (edge_storage != nullptr)
        allocator->free(edge_storage);

    // The result is rendered at the resolution of the colour, either into a temporary screen or,
    // with temporal anti-aliasing, into the history buffer of the context. Without temporal
    // anti-aliasing the temporary screen is scaled into the render buffer of the caller, or the
    // result is drawn into it directly when no temporary screen is used.
    Context::History* history = nullptr;
    TextureData* temporary_screen = nullptr;
    bool render_to_output = false;

    if (variation == 0) {
        if (mAllowTemporaryTarget) {
            // The temporary screen takes the format of the colour target that is drawn to.
            temporary_screen = allocator->alloc(
                draw_context, sead::SafeString("temporaryScreen"),
                arg.mRenderBuffer->getRenderTargetColor(0)->getTextureFormat(), src_width,
                src_height, 1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(0),
                true, false);

            context.mRenderTargetColor.applyTextureData(*temporary_screen);
            context.mRenderBuffer.setRenderTargetColorNullAll();
            context.mRenderBuffer.setRenderTargetDepth(nullptr);
            context.mRenderBuffer.setPhysicalArea(src_viewport);
            context.mRenderBuffer.setVirtualSize(
                sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
            context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
            context.mRenderBuffer.bind(draw_context);
        } else {
            render_to_output = true;
            if (mBindAllTargets)
                arg.mRenderBuffer->bind_(draw_context, 0xff);
            else
                arg.mRenderBuffer->bind(draw_context);
            arg.mViewport->apply(draw_context, *arg.mRenderBuffer);
        }
    } else {
        history = prepareHistoryBuffer_(
            context_index, context.mHistoryIndex,
            arg.mRenderBuffer->getRenderTargetColor(0)->getTextureFormat(), src_size);

        context.mRenderTargetColor.applyTextureData(history->mTextureData);
        context.mRenderBuffer.setRenderTargetColorNullAll();
        context.mRenderBuffer.setRenderTargetDepth(nullptr);
        context.mRenderBuffer.setPhysicalArea(src_viewport);
        context.mRenderBuffer.setVirtualSize(
            sead::Vector2f(src_viewport.getSizeX(), src_viewport.getSizeY()));
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mRenderBuffer.bind(draw_context);
    }

    if (use_compute_utility) {
        // The utility pass blends the weights into the colour as a compute shader.
        TextureImage image(0, 0);

        context.mTextureSampler0.applyTextureData(*weight_map);

        ShaderProgram* program = mSmaaCUtilityPrograms[0];
        program->activate(draw_context, true);

        const TextureData* target = render_to_output ? arg.mRenderBuffer->getRenderTargetColor(0) :
                                                       &context.mRenderTargetColor;
        image.applyTextureData(*target);
        image.activate(draw_context, program->getImageLocation(0));

        bindUniformBlock(draw_context, context.mUniformBlock, program->getUniformBlockLocation(0));

        arg.mColorSampler->activate(draw_context, program->getSamplerLocation(0), -1, false);
        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(5), -1, false);

        const sead::Vector2f& size = render_to_output ? output_size : src_size;
        program->dispatchCompute(draw_context, sead::Mathf::ceil(size.x / cSmaaThreadGroupSize.x),
                                 sead::Mathf::ceil(size.y / cSmaaThreadGroupSize.y), 1);

        image.invalidateGPUWriteCache(draw_context);
    } else {
        context.mTextureSampler0.applyTextureData(*weight_map);

        ShaderProgram* program = mSmaaComposeProgram;
        program->activate(draw_context, true);

        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &texel_size);
        uniform = program->getUniform(5);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 4, &blend_param);

        arg.mColorSampler->activate(draw_context, program->getSamplerLocation(0), -1, false);
        context.mTextureSampler0.activate(draw_context, program->getSamplerLocation(5), -1, false);

        graphics_context.apply(draw_context);

        utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);
        drawIndexStream(draw_context, getQuadTriangleIndexStream());
    }

    allocator->free(weight_map);

    if (variation == 0) {
        // The temporary screen covers the colour and is scaled into the render buffer of the
        // caller, which keeps the resolution of the output.
        if (temporary_screen != nullptr) {
            context.mRenderBuffer.invalidateGPUCache(draw_context);
            if (mBindAllTargets)
                arg.mRenderBuffer->bind_(draw_context, 0xff);
            else
                arg.mRenderBuffer->bind(draw_context);
            arg.mViewport->apply(draw_context, *arg.mRenderBuffer);

            TextureSampler sampler;
            sampler.applyTextureData(*temporary_screen);
            utl::ImageFilter2D::drawTextureQuadTriangle(draw_context, sampler);
        }
    } else {
        // The resolve writes the result into the render buffer of the caller and, when there is a
        // valid history, blends it with the previous frame.
        context.mRenderBuffer.invalidateGPUCache(draw_context);
        // A context always has at least one history buffer, so the modulo cannot divide by zero.
        const s32 history_index =
            (context.mHistoryIndex + context.mHistoryNum - 1) % context.mHistoryNum;
        const Context::History& prev_history = context.getHistory_(history_index);

        if (mBindAllTargets)
            arg.mRenderBuffer->bind_(draw_context, 0xff);
        else
            arg.mRenderBuffer->bind(draw_context);
        arg.mViewport->apply(draw_context, *arg.mRenderBuffer);
        graphics_context.apply(draw_context);

        if (!prev_history.mIsValid) {
            utl::ImageFilter2D::drawTextureQuadTriangle(draw_context, history->mTextureSampler);
        } else {
            TextureSampler reprojection_sampler;

            const bool reprojection = arg.mSmaaReprojectionTextureData != nullptr;
            ShaderProgram* program = mSmaaResolvePrograms[reprojection ? 1 : 0];
            program->activate(draw_context, true);

            UniformLocation* uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 4, &texel_size);
            uniform = program->getUniform(4);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 4, &reprojection_param);
            uniform = program->getUniform(5);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 4, &blend_param);

            history->mTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1,
                                              false);
            prev_history.mTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1,
                                                  false);

            if (reprojection) {
                reprojection_sampler.applyTextureData(*arg.mSmaaReprojectionTextureData);
                reprojection_sampler.activate(draw_context, program->getSamplerLocation(2), -1,
                                              false);
            }

            utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(
                draw_context);
            drawIndexStream(draw_context, getQuadTriangleIndexStream());
        }
    }

    if (temporary_screen != nullptr)
        allocator->free(temporary_screen);
}

}  // namespace agl::pfx
