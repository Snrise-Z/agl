#include "postfx/aglFilterAA.h"

#include <nvn/nvn.h>
#include <gfx/seadGraphicsContext.h>

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGraphicsContextFields.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureEnum.h"
#include "detail/aglShaderHolder.h"

namespace agl::pfx {

namespace {

/// The values the boolean, quality and fetch type variation macros take, in the order of their
/// value index.
const char* const cMacroValues[] = {"0", "1", "2", "3", "4", "5", "6"};

}  // namespace

FilterAA::Context::Context() {}

// NON_MATCHING: the same members are destroyed in the same order; only the compiler's scheduling
// of the address computations and its choice of scratch register for the GPUMemBlock vtable
// pointer differ.
FilterAA::Context::~Context() {}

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

        GraphicsContextFields& graphics_context =
            *reinterpret_cast<GraphicsContextFields*>(&mContexts[i].mGraphicsContext);
        graphics_context.mAlphaTestEnable = false;
        graphics_context.mDepthFunc = static_cast<sead::Graphics::DepthFunc>(NVN_DEPTH_FUNC_ALWAYS);
        mContexts[i].mGraphicsContext.setBlendEnableMask(0);
        mContexts[i].mGraphicsContext.setDepthTestEnable(false);
        mContexts[i].mGraphicsContext.setDepthWriteEnable(false);
        mContexts[i].mGraphicsContext.setColorMask(0xf);
        graphics_context.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE);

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

}  // namespace agl::pfx
