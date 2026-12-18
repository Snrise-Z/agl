#include "effect/aglFxCloud.h"

#include <cstring>
#include <basis/seadNew.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include <gfx/seadGraphicsContext.h>
#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "common/aglDrawContext.h"
#include "common/aglGraphicsContextFields.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureDataImageAccessor.h"
#include "detail/aglShaderHolder.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::fx {

Cloud::Context::Context() {}

// NON_MATCHING: the compiler keeps the address of one uniform block in a callee-saved register
// instead of recomputing it for its destructor call; the same members are destroyed in the same
// order.
Cloud::Context::~Context() {}

// NON_MATCHING: the compiler orders the independent stores that initialize the tail fields and the
// fog colour differently; the constructed members and their values are identical.
Cloud::Cloud()
    : agl::utl::IParameterIO("aglclwd", 0), mIsEnable(true, "IsEnable", "有効", &mParameterObj),
      mIsDrawReduceBuffer(true, "mIsDrawReduceBuffer", "縮小バッファに描く", &mParameterObj),
      mIsDisableFarClip(true, "mIsDisableFarClip", "farクリップ無効", &mParameterObj),
      mIsDisableDepthTest(false, "mIsDisableDepthTest", "デプステスト無効", &mParameterObj),
      mIsSyncSunPosition(false, "mIsSyncSunPosition ", "太陽位置を連動", &mParameterObj),
      mDrawOrder(0, "mDrawOrder", "雲の描画順", &mParameterObj),
      mCloudColorScale(1.0f, "mCloudColorScale", "雲の色倍率", &mParameterObj),
      mFogColor(sead::Color4f(0.5f, 0.5f, 0.5f, 0.0f), "mFogColor", "フォグカラー", &mParameterObj),
      mFogNear(5000.0f, "mFogNear", "フォグNear", &mParameterObj),
      mFogFar(20000.0f, "mFogFar", "フォグFar", &mParameterObj),
      mAttenuationForSky(1.0f, "mAttenuationForSky", "空に対する減衰", &mParameterObj),
      mSunOccBufSize(8, "mSunOccBufSize", "太陽遮蔽バッファサイズ", &mParameterObj) {
    addObj(&mParameterObj, "Cloud");
    addObj(&mCloudParam[0].mParameterObj, "CloudParam0");
    addObj(&mCloudParam[1].mParameterObj, "CloudParam1");
    addObj(&mCloudParam[2].mParameterObj, "CloudParam2");

    mReduceBufferScale = sead::Vector2f(0.5f, 0.5f);
    mSkyScaleFactor.set(1.0f, 1.0f);
    mCloudDrawParam = 0;
    mIsCloudTextureValid = false;

    for (s32 i = 0; i < 3; ++i)
        for (s32 j = 0; j < 6; ++j)
            mCloudParam[i].mExtraShaderValue[j] = 0.0;

    mCloudTextureNum = 0;
    mSunOccTexScale = mSunOccBufSize.ref();
    mIsForceReduceBuffer = false;
}

// NON_MATCHING: the compiler schedules the independent destructor calls (debug page clean-up,
// vertex buffers, GPU memory blocks) in a different order; the same objects are destroyed.
Cloud::~Cloud() {
    if (mIsSunOccAllocated)
        freeSunOccRenderTexture();

    if (mpContexts) {
        delete[] mpContexts;
        mpContexts = nullptr;
        mContextNum = 0;
    }

    mVertexMemBlock.freeBuffer();
    mIndexMemBlock.freeBuffer();
    mSunOccVertexMemBlock.freeBuffer();
    mSunOccIndexMemBlock.freeBuffer();
}

// NON_MATCHING: identical initialisation; the original walks the uniform blocks of the declaring
// context with running pointers and advances the view loop with a pointer and an equality trip
// check instead of an index, and keeps more of the loop state in registers, so the stack frame is
// one slot smaller. The same blocks are declared and the same declarations are copied.
void Cloud::initialize(s32 contextNum, sead::Heap* heap) {
    if (contextNum > 0) {
        Context* contexts = new (heap, 8, std::nothrow) Context[contextNum];
        if (contexts) {
            mContextNum = contextNum;
            mpContexts = contexts;
        }
    }

    // Every cloud layer uses 27 uniform blocks: eight of them describe the noise and shading of one
    // step of the procedural texture, the twenty-fifth describes the sun occlusion lookup. Only the
    // first context declares the blocks from scratch, the other views copy the declarations.
    for (s32 viewIdx = 0; viewIdx < mContextNum; ++viewIdx) {
        Context& context = mpContexts[viewIdx];
        context.mPosition.set(0.0f, 0.0f, 0.0f);
        context.mIsReady = true;

        for (s32 step = 0; step < 3; ++step) {
            UniformBlock* blocks = &context.mUniformBlock[step * 8];
            UniformBlock& sunOccBlock = context.mUniformBlock[24 + step];
            if (viewIdx == 0) {
                for (s32 i = 0; i < 8; ++i) {
                    blocks[i].startDeclare(4, heap);
                    blocks[i].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                    blocks[i].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                    blocks[i].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                    blocks[i].declare_(UniformBlock::Type_Bool, 1, 0, 1);
                    blocks[i].create(heap, 2, 1);
                }

                sunOccBlock.startDeclare(67, heap);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
                sunOccBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
            } else {
                for (s32 i = 0; i < 8; ++i) {
                    blocks[i].declare(mpContexts[0].mUniformBlock[step * 8 + i]);
                    blocks[i].create(heap, 2, 1);
                }

                sunOccBlock.declare(mpContexts[0].mUniformBlock[24 + step]);
            }

            sunOccBlock.create(heap, 2, 1);
        }
    }

    mCalcToggle = 0;
    initVertex_(24, 12, heap);
    initIndex_(24, 12, heap);
    const u32 sunOccSize = static_cast<u32>(mSunOccTexScale);
    initVertexSunOcc_(sunOccSize, heap);
    initIndexSunOcc_(sunOccSize, heap);
    allocSunOccRenderTexture(heap);

    mDebugTexturePage.setUp(contextNum, "Cloud", heap);
}

void Cloud::freeSunOccRenderTexture() const {
    mIsSunOccAllocated = false;

    for (s32 i = 0; i < 2; ++i) {
        if (mContext[i].mpTextureData) {
            delete mContext[i].mpTextureData;
            mContext[i].mpTextureData = nullptr;
        }

        if (mContext[i].mMemAddr.isValid()) {
            mContext[i].mMemAddr.deleteGPUMemBlock();
            mContext[i].mMemAddr.invalidate();
        }
    }
}

// NON_MATCHING: identical geometry; the original keeps the vertex index as a running byte offset
// instead of recomputing it, evaluates the sine, cosine and square root at different points and
// constructs an extra GPU memory address object whose result is unused, which changes the register
// allocation.
//
// Builds the dome the cloud is drawn with. The vertices of one row all sit on a circle whose radius
// shrinks cubically towards the pole; the height follows a clamped sphere and is lowered a little
// so the dome is flattened. The last vertex is the pole the top row is fanned around.
void Cloud::initVertex_(s32 numAround, s32 numHeight, sead::Heap* heap) {
    const s32 vertexNum = numHeight * numAround;
    mVertexMemBlock.allocBuffer_((vertexNum + 1) * sizeof(Vertex), heap, 8,
                                 MemoryAttribute::Default);
    s32 poleIndex = 0;
    if (numHeight > 0 && numAround > 0) {
        const f32 heightStep = 1.0f / static_cast<f32>(numHeight);
        const f32 angleStep = sead::Mathf::pi2() / static_cast<f32>(numAround);
        s32 rowBase = 0;
        for (s32 i = 0; i < numHeight; ++i) {
            const f32 h = 1.0f - heightStep * static_cast<f32>(i);
            const f32 r0 = 1.0f - h;
            const f32 radius = 1.0f - r0 * r0 * r0;
            for (s32 j = 0; j < numAround; ++j) {
                const f32 angle = angleStep * static_cast<f32>(j);
                const f32 sin = sead::Mathf::sin(angle);
                const f32 cos = sead::Mathf::cos(angle);
                f32 y = sead::Mathf::sqrt(1.0f - radius * radius);
                if (y < 0.1f)
                    y = (0.1f - y) * -0.3f + 0.1f;
                y -= 0.07f;

                Vertex* vtx =
                    reinterpret_cast<Vertex*>(mVertexMemBlock.getAlignmentAddress()) + rowBase + j;
                vtx->mPosition.set(radius * sin, y, radius * cos);
            }
            rowBase += numAround;
        }
        poleIndex = vertexNum;
    }

    reinterpret_cast<Vertex*>(mVertexMemBlock.getAlignmentAddress())[poleIndex].mPosition.set(
        0.0f, 1.0f, 0.0f);

    mVertexBuffer.setUpBuffer(GPUMemAddrBase(mVertexMemBlock, 0).getVoidAddr(), sizeof(Vertex),
                              mVertexMemBlock.getMemoryBufferSize());
    mVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float, 0,
                              false);
    mVertexAttribute.create(1, heap);
    mVertexAttribute.setVertexStream(0, &mVertexBuffer, 0);
    mVertexAttribute.setUp();
}

// NON_MATCHING: identical indices; the original biases the running element offset of every group
// of six by its last element (so the later writes use negative displacements), constructs an extra
// GPU memory address object whose result is unused, and holds the index and value temporaries in
// different registers.
//
// Builds the triangle list connecting the dome vertices: two triangles per grid cell, plus a fan
// from the last row to the pole. The triangles at the seam wrap to the first column.
void Cloud::initIndex_(s32 numAround, s32 numHeight, sead::Heap* heap) {
    const s32 lastRowBase = (numHeight - 1) * numAround;
    mIndexMemBlock.allocBuffer_((lastRowBase * 6 + numAround * 3) * sizeof(u16), heap, 8,
                                MemoryAttribute::Default);
    const s32 wrap = 1 - numAround;
    s32 index = 0;
    if (numHeight > 1) {
        for (s32 i = 0; i < numHeight - 1; ++i) {
            for (s32 j = 0; j < numAround; ++j) {
                const s32 base = i * numAround + j;
                const s32 next = (j == numAround - 1) ? wrap : 1;
                reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 0] =
                    static_cast<u16>(base);
                reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 1] =
                    static_cast<u16>(base + next);
                reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 2] =
                    static_cast<u16>(base + numAround);
                reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 3] =
                    static_cast<u16>(base + next);
                reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 4] =
                    static_cast<u16>(base + numAround + next);
                reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 5] =
                    static_cast<u16>(base + numAround);
                index += 6;
            }
        }
    }

    if (numAround > 0) {
        const s32 pole = numHeight * numAround;
        index = lastRowBase * 6;
        for (s32 j = 0; j < numAround; ++j) {
            const s32 base = lastRowBase + j;
            const s32 next = (j == numAround - 1) ? wrap : 1;
            reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 0] =
                static_cast<u16>(base);
            reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 1] =
                static_cast<u16>(base + next);
            reinterpret_cast<u16*>(mIndexMemBlock.getAlignmentAddress())[index + 2] =
                static_cast<u16>(pole);
            index += 3;
        }
    }

    mIndexStream.setUpStream_(GPUMemAddrBase(mIndexMemBlock, 0).getVoidAddr(),
                              cIndexStreamFormat_U16, mIndexMemBlock.getMemoryBufferSize() / 2);
    mIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLES);
}

// NON_MATCHING: identical geometry; the original keeps the vertex index as a running byte offset
// instead of recomputing it, evaluates the two scaled coordinates at different points and
// constructs an extra GPU memory address object whose result is unused, which changes the register
// allocation.
//
// Builds the flat grid of vertices the sun occlusion texture is rasterized with. The grid is
// centred on the origin and scaled so the buffer covers [-1, 1] in both axes.
void Cloud::initVertexSunOcc_(u32 size, sead::Heap* heap) {
    const s32 vertexNum = size * size;
    mSunOccVertexMemBlock.allocBuffer_(vertexNum * sizeof(Vertex), heap, 8,
                                       MemoryAttribute::Default);
    if (size > 0) {
        const f32 step = 2.0f / static_cast<f32>(size - 1);
        const s32 half = static_cast<s32>(size / 2);
        s32 rowBase = 0;
        for (s32 i = 0; i < static_cast<s32>(size); ++i) {
            for (s32 j = 0; j < static_cast<s32>(size); ++j) {
                Vertex* vtx =
                    reinterpret_cast<Vertex*>(mSunOccVertexMemBlock.getAlignmentAddress()) +
                    rowBase + j;
                vtx->mPosition.set(step * (static_cast<f32>(i - half) + 0.05f), 1.0f,
                                   step * (static_cast<f32>(j - half) + 0.05f));
            }
            rowBase += static_cast<s32>(size);
        }
    }

    mSunOccVertexBuffer.setUpBuffer(GPUMemAddrBase(mSunOccVertexMemBlock, 0).getVoidAddr(),
                                    sizeof(Vertex), mSunOccVertexMemBlock.getMemoryBufferSize());
    mSunOccVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_B32_float, 0,
                                    false);
    mSunOccVertexAttribute.create(1, heap);
    mSunOccVertexAttribute.setVertexStream(0, &mSunOccVertexBuffer, 0);
    mSunOccVertexAttribute.setUp();
}

// NON_MATCHING: the same uniforms, values and order; the original assembles the dome matrix of
// each layer as the product of a translation and a scale matrix, and the compiler schedules the
// matrix products and the parameter copies differently throughout and lays the transient values
// out in a different stack frame. Codegen only.
//
// Uploads the per-view cloud uniforms. Every cloud layer owns two uniform blocks in the context of
// the view: one with the matrices the dome is drawn with, and one with the shading parameters of
// the layer. `block_index` selects which of the eight matrix blocks of a layer is written and
// `flag` selects whether the cloud colour of the layer is scaled.
void Cloud::updateViewGPU(s32 view_index, const sead::Matrix34f& view_mtx,
                          const sead::Matrix44f& proj_mtx, f32 near, f32 far, bool flag,
                          s32 block_index) {
    Context& context = getContext_(view_index);
    if (!context.mIsReady)
        return;

    const f32 depth_range = far - near;

    for (s32 i = 0; i < 3; ++i) {
        CloudParam& param = mCloudParam[i];

        sead::Matrix44f proj = proj_mtx;

        const f32 sky_scale = param.mSkyScale.ref();
        const f32 sky_distance = sky_scale * mSkyScaleFactor.x;
        if (mIsDisableFarClip.ref() && far < sky_distance) {
            // Push the far plane to infinity so the dome is never clipped away.
            proj.m[2][2] = -(sky_distance + near) / (sky_distance - near);
            proj.m[2][3] = -2.0f * sky_distance * near / (sky_distance - near);
        }

        // The dome is centred on the view position; its radius follows the sky scale and its
        // height the sky height of the layer.
        const f32 dome_radius = sky_scale * mSkyScaleFactor.y;
        const f32 dome_height = param.mSkyHeight.ref() * mSkyScaleFactor.y;

        const sead::Vector3f& pos = context.mPosition;
        const sead::Matrix44f dome(dome_radius, 0.0f, 0.0f, pos.x, 0.0f, dome_height, 0.0f, pos.y,
                                   0.0f, 0.0f, dome_radius, pos.z, 0.0f, 0.0f, 0.0f, 1.0f);

        const sead::Matrix44f view(view_mtx);

        sead::Matrix44f proj_view;
        proj_view.setMul(proj, view);

        sead::Matrix44f mvp;
        mvp.setMul(proj_view, dome);

        sead::Matrix44f model_view;
        model_view.setMul(view, dome);

        UniformBlock& matrix_block = context.mUniformBlock[i * 8 + block_index];
        matrix_block.setData_(matrix_block.mGpuAddr, 0, &mvp, 0, 4);
        matrix_block.setData_(matrix_block.mGpuAddr, 1, &model_view, 0, 4);
        matrix_block.setData_(matrix_block.mGpuAddr, 2, &proj, 0, 4);
        setParam_(matrix_block, 3, mNoiseTime);
        flushUniformBlock_(matrix_block);

        UniformBlock& param_block = context.mUniformBlock[24 + i];

        // The alpha multiplier is stretched so that the cloud never becomes fully opaque.
        const f32 alpha_threshold = param.mAlphaThreshold.ref();
        f32 alpha_mul = param.mAlphaMul.ref();
        if (alpha_threshold != 1.0f)
            alpha_mul *= 1.0f / (1.0f - alpha_threshold);

        setParam_(param_block, 0x00, mCloudDrawParam);
        setParam_(param_block, 0x01, param.mDistotion.ref());
        setParam_(param_block, 0x02, param.mDensity.ref());
        setParam_(param_block, 0x03, static_cast<f32>(param.mExtraShaderValue[2]));
        setParam_(param_block, 0x04, static_cast<f32>(param.mExtraShaderValue[3]));
        setParam_(param_block, 0x05, static_cast<f32>(param.mExtraShaderValue[4]));
        setParam_(param_block, 0x06, static_cast<f32>(param.mExtraShaderValue[5]));
        setParam_(param_block, 0x07, param.mNoiseScale1.ref());
        setParam_(param_block, 0x08, param.mNoiseScale2.ref());
        setParam_(param_block, 0x09, param.mNoiseDensity1.ref());
        setParam_(param_block, 0x0a, param.mNoiseDensity2.ref());
        setParam_(param_block, 0x0b, param.mEmbossWidth.ref());
        setParam_(param_block, 0x0c, param.mEmbossDensity.ref());
        setParam_(param_block, 0x0d, param.mHilightPower.ref());
        setParam_(param_block, 0x0e, param.mShadowPower.ref());
        setParam_(param_block, 0x0f, param.mHighlightRange.ref());
        setParam_(param_block, 0x10, param.mHighlightAmbient.ref());
        setParam_(param_block, 0x11, alpha_mul);
        setParam_(param_block, 0x12, alpha_threshold);
        setParam_(param_block, 0x13, param.mBacklightPower.ref());
        setParam_(param_block, 0x14, param.mBacklightRange.ref());
        setParam_(param_block, 0x15, param.mBacklightParam0.ref());
        setParam_(param_block, 0x16, param.mBacklightParam1.ref());
        setParam_(param_block, 0x17, param.mBaseTexScale.ref());
        setParam_(param_block, 0x18, static_cast<f32>(param.mExtraShaderValue[0]));
        setParam_(param_block, 0x19, static_cast<f32>(param.mExtraShaderValue[1]));
        if (mIsSyncSunPosition.ref()) {
            setParam_(param_block, 0x1a, param.mSyncedSunPosX);
            setParam_(param_block, 0x1b, param.mSyncedSunPosY);
        } else {
            setParam_(param_block, 0x1a, param.mSunPosX.ref());
            setParam_(param_block, 0x1b, param.mSunPosY.ref());
        }
        setParam_(param_block, 0x1c, param.mFarUVPow.ref());
        setParam_(param_block, 0x1d, param.mFarUVMul.ref());
        setParam_(param_block, 0x1e, param.mFarDensityChgStart.ref());
        setParam_(param_block, 0x1f, param.mFarDensityChgEnd.ref());
        setParam_(param_block, 0x20, param.mFarDensityChgPower.ref());
        setParam_(param_block, 0x21, param.mFarAlphaChgStart.ref());
        setParam_(param_block, 0x22, param.mFarAlphaChgEnd.ref());
        setParam_(param_block, 0x23, param.mFarAlphaChgPower.ref());
        setParam_(param_block, 0x24, param.mPosDensityChgX.ref());
        setParam_(param_block, 0x25, param.mPosDensityChgY.ref());
        setParam_(param_block, 0x26, param.mPosDensityChgRange.ref());
        setParam_(param_block, 0x27, param.mPosDensityChgPower.ref());
        setParam_(param_block, 0x28, param.mCloudTexBlendRate.ref());
        setParam_(param_block, 0x29, flag ? mCloudColorScale.ref() : 1.0f);
        setParam_(param_block, 0x2a, 1.0f / mCloudColorScale.ref());
        setParam_(param_block, 0x2b, param.mScatterHeight.ref());
        setParam_(param_block, 0x2c, 1.0f - param.mScatterAmb.ref());
        setParam_(param_block, 0x2d, param.mSunOccChkSize.ref());
        setParam_(param_block, 0x2e, param.mFarDistotionChgStart.ref());
        setParam_(param_block, 0x2f, param.mFarDistotionChgEnd.ref());
        setParam_(param_block, 0x30, param.mFarDistotionChgPower.ref());
        setParam_(param_block, 0x3d, param.mDarkSideNoiseParam.ref());
        setParam_(param_block, 0x3e, param.mLightSideNoiseParam.ref());
        setParam_(param_block, 0x3f, param.mDebugParam0.ref());
        setParam_(param_block, 0x40, param.mDebugParam1.ref());
        setParam_(param_block, 0x41, param.mDebugParam2.ref());
        setParam_(param_block, 0x42, param.mDebugParam3.ref());
        setParam_(param_block, 0x31, param.mBaseColor.ref() * param.mBaseColorIntensity.ref());
        setParam_(param_block, 0x32,
                  param.mHilightColor.ref() * param.mHilightColorIntensity.ref());
        setParam_(param_block, 0x33, param.mShadowColor.ref() * param.mShadowColorIntensity.ref());
        setParam_(param_block, 0x34, param.mBacklightColor.ref());
        param_block.setData_(param_block.mGpuAddr, 0x35, &dome, 0, 4);
        setParam_(param_block, 0x36, mFogColor.ref());

        // The ranges the shader linearises the depth and blends the fog with.
        const f32 fog_near = mFogNear.ref();
        const f32 fog_range = mFogFar.ref() - fog_near;
        const sead::Vector4f depth_param(1.0f / fog_range, fog_near * (1.0f / fog_range),
                                         fog_near / depth_range, depth_range / fog_range);
        setParam_(param_block, 0x37, depth_param);

        const sead::Vector4f sky_attenuation(0.0f, mAttenuationForSky.ref(), 0.0f, 0.0f);
        setParam_(param_block, 0x38, sky_attenuation);

        setParam_(param_block, 0x39, mViewMatrix.m[0]);
        setParam_(param_block, 0x3a, mViewMatrix.m[1]);
        setParam_(param_block, 0x3b, mViewMatrix.m[2]);
        setParam_(param_block, 0x3c, mViewMatrix.m[3]);

        flushUniformBlock_(param_block);

        if (mCloudTextureNum != 0) {
            bindCloudTexture_(param.mBaseTextureNo.ref(), param.mBaseTextureData,
                              param.mBaseTextureSampler);
            bindCloudTexture_(param.mNoiseTextureNo.ref(), param.mBaseTextureDataBlend,
                              param.mNoiseTextureSampler);
            bindCloudTexture_(param.mBaseTextureNo_Blend.ref(), param.mNoiseTextureData,
                              param.mNoiseTextureSamplerBlend);
            bindCloudTexture_(param.mNoiseTextureNo_Blend.ref(), param.mNoiseTextureDataBlend,
                              param.mSubTextureSampler);
        }
    }
}

void Cloud::draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
                 s32 block_index) const {
    drawCloudImpl(draw_context, view_index, render_buffer, false, block_index);
}

// NON_MATCHING: identical logic; the register allocator assigns the context pointer and the
// context count to different registers than the original. Codegen only.
void Cloud::finishRenderTexture(DrawContext* draw_context, s32 view_index) const {
    getContext_(view_index).mRenderTargetColor.invalidateGPUCache(draw_context);
}

void Cloud::clearCloudTexture() {
    mCloudTextureNum = 0;
}

void Cloud::addCloudTexture(const sead::SafeString& name, const TextureSampler* sampler) {
    if (mCloudTextureNum == cCloudTextureNum)
        return;

    // The default cloud texture "cloudTexture" is not registered again.
    if (name.comparen("cloudTexture", 12) == 0)
        return;

    Texture& texture = mCloudTexture[mCloudTextureNum++];
    texture.mName = name;
    texture.mpSampler = sampler;
}

// NON_MATCHING: identical indices; the original keeps a GPU memory address temporary from the
// allocation alive across the fill loop and constructs a second one for setUpStream_, so its
// frame is one slot larger. Codegen only.
void Cloud::initIndexSunOcc_(u32 size, sead::Heap* heap) {
    const u32 index_num = size * size;
    mSunOccIndexMemBlock.allocBuffer_(index_num * sizeof(u16), heap, 4, MemoryAttribute::Default);

    for (s32 i = 0; i < static_cast<s32>(index_num); ++i)
        reinterpret_cast<u16*>(mSunOccIndexMemBlock.getAlignmentAddress())[i] = static_cast<u16>(i);

    mSunOccIndexStream.setUpStream_(GPUMemAddrBase(mSunOccIndexMemBlock, 0).getVoidAddr(),
                                    cIndexStreamFormat_U16,
                                    mSunOccIndexMemBlock.getMemoryBufferSize() / 2);
    mSunOccIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_POINTS);
}

// NON_MATCHING: the same texture is created and bound; the original keeps an extra GPU memory
// address temporary alive across the loop and copies it into the address passed to setUpStream_,
// so its stack frame is one slot larger. Codegen only.
void Cloud::allocSunOccRenderTexture(sead::Heap* heap) {
    if (mIsSunOccAllocated)
        return;

    mIsSunOccAllocated = true;
    mSunOccTexScale = static_cast<f32>(mSunOccBufSize.ref());
    const s32 size = static_cast<s32>(mSunOccTexScale);
    const f32 size_f = static_cast<f32>(size);

    for (s32 i = 0; i < 2; ++i) {
        Context& context = mContext[i];
        context.mpTextureData = nullptr;

        context.mRenderBuffer.setVirtualSize(sead::Vector2f(size_f, size_f));
        context.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, size_f, size_f);

        context.mTextureData.initialize_(TextureType::cTextureType_2D,
                                         TextureFormat::cTextureFormat_R32_G32_B32_A32_float,
                                         static_cast<u32>(size), static_cast<u32>(size), 1, 1,
                                         TextureAttribute(1), MultiSampleType(0), true);

        const TextureDataAccessor* texture =
            static_cast<const TextureDataAccessor*>(&context.mTextureData);
        const u32 storage_size = texture->mSurface.mStorageSize;
        const u32 alignment = texture->mSurface.mAlignment;
        GPUMemBlock<u8>* mem_block = new (heap, 8) GPUMemBlock<u8>;
        mem_block->allocBuffer_(storage_size, heap, alignment, MemoryAttribute::Default);

        GPUMemAddrBase addr(*mem_block, 0);
        context.mMemAddr = addr;
        context.mTextureData.setImagePtr(addr.getVoidAddr(), 0);

        memset(context.mMemAddr.getAlignmentAddress(), 0, storage_size);
        context.mMemAddr.flushCPUCache(storage_size);

        context.mTextureSampler.applyTextureData(context.mTextureData);
        context.mRenderTargetColor.applyTextureData(context.mTextureData);
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
    }
}

// NON_MATCHING: the same render pass and read-back; the original classifies the pixels with a
// floating-point compare and a bit test of the raw word and lays the loop state out differently,
// and the clamp of the average is emitted as a branchless max/min pair. Codegen only.
//
// Renders the cloud into the sun occlusion target of the other double-buffered context and reads
// it back to measure how much of it the sun covers. The measured coverage is stored inverted as
// the sun occlusion scale.
void Cloud::drawSunOcc(DrawContext* draw_context, s32 view_index,
                       const RenderBuffer& render_buffer) const {
    const s32 prev_index = mSunOccIndex;
    mSunOccIndex = 1 - prev_index;

    Context& context = mContext[prev_index];
    context.mRenderBuffer.bind(draw_context);

    sead::Viewport viewport(context.mRenderBuffer);
    viewport.apply(draw_context, context.mRenderBuffer);

    context.mRenderBuffer.clear(draw_context, 1, sead::Color4f(0.0f, 0.0f, 0.0f, 1.0f), 1.0f, 0);
    drawCloudImpl(draw_context, view_index, render_buffer, true, 0);

    context.mTextureData.invalidateCPUCache();
    context.mRenderTargetColor.invalidateGPUCache(draw_context);

    const f32 scale = mIsForceReduceBuffer ? 1.0f : 1.0f / mCloudColorScale.ref();

    TextureDataImageAccessor accessor;
    accessor.setLinearTexture(&context.mTextureData);

    const s32 size = static_cast<s32>(mSunOccTexScale);
    const f32 pixel_num = static_cast<f32>(size * size);

    f32 sum = 0.0f;
    f32 count = 0.0f;
    if (size >= 1) {
        for (s32 y = 0; y < size; ++y) {
            for (s32 x = 0; x < size; ++x) {
                sead::Vector4u color;
                accessor.peek(&color, x, y);

                const f32 value = scale * *reinterpret_cast<f32*>(&color.x);
                if (!(value > 5.0f) && !sead::Mathf::isNan(value)) {
                    sum += value;
                    count += 1.0f;
                }
            }
        }
    }

    if (count == pixel_num) {
        const f32 average = sead::Mathf::clamp(sum / count, 0.0f, 1.0f);
        mSunOccScale = 1.0f - average;
    }
}

// The shader program of the cloud and the orders the three cloud layers are drawn in for the three
// draw order parameters. The layer order changes which layer is drawn first.
static constexpr s32 cCloudProgramIndex = 182;
static constexpr s32 cLayerDrawOrder[3][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}};

// NON_MATCHING: the same program, blocks, samplers and geometry are bound and drawn; the original
// schedules the blend target stores, the sampler activations and the address temporaries in a
// different order and keeps several layer flags in registers across the loop instead of reloading
// them, so the stack frame and register allocation differ throughout. Codegen only.
//
// Draws every enabled layer of the cloud with the shader variation selected by the layer's
// parameters. sun_occ selects the pass that rasterizes the sun occlusion buffer instead of the
// cloud, and block_index selects which of the layer's matrix blocks is bound.
void Cloud::drawCloudImpl(DrawContext* draw_context, s32 view_index,
                          const RenderBuffer& render_buffer, bool sun_occ, s32 block_index) const {
    Context& context = getContext_(view_index);
    if (!mIsEnable.ref() || !context.mIsReady)
        return;

    // The destination colour factor of the blend: the sun occlusion pass writes the coverage
    // directly, the cloud pass blends it in.
    const s32 blend_dst_color = sun_occ ? 2 : 6;

    for (s32 order = 0; order < 3; ++order) {
        const s32 layer = cLayerDrawOrder[mDrawOrder.ref()][order];
        const CloudParam& param = mCloudParam[layer];
        if (!param.mIsEnable.ref())
            continue;

        const f32 blend_rate = param.mCloudTexBlendRate.ref();
        const bool blend_enabled =
            param.mbCloudTexBlend.ref() && blend_rate > 0.0f && blend_rate < 1.0f;

        // One variation bit selects each of the shader features of the layer.
        s32 variation = 0;
        if (param.mUseScatter.ref())
            variation |= 1;
        if (param.mUseProcedualTexture.ref() || mCloudTextureNum == 0)
            variation |= 2;
        if (param.mUseDebugDispSun.ref() || sun_occ)
            variation |= 4;
        if (blend_enabled)
            variation |= 8;

        sead::GraphicsContext graphics_context;
        GraphicsContextFields& fields =
            *reinterpret_cast<GraphicsContextFields*>(&graphics_context);
        fields.mPolygonOffsetFillEnable = 1;
        fields.mPolygonOffsetFactor = mCloudScrollValue.x;
        fields.mPolygonOffsetUnits = mCloudScrollValue.y;
        fields.mPolygonOffsetClamp = 0.0f;
        fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE);
        fields.mDepthTestEnable = !mIsDisableDepthTest.ref() && !sun_occ;
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setColorMask(graphics_context.getColorMask() | 0xf);

        GraphicsContextFields::BlendTarget& blend_target = fields.mBlendTargets[0];
        blend_target.sourceColorFactor =
            static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_SRC_ALPHA);
        blend_target.sourceAlphaFactor = static_cast<sead::Graphics::BlendFactor>(
            (mIsDrawReduceBuffer.ref() || mIsForceReduceBuffer) ? NVN_BLEND_FUNC_ZERO :
                                                                  NVN_BLEND_FUNC_SRC_ALPHA);
        blend_target.destinationColorFactor =
            static_cast<sead::Graphics::BlendFactor>(blend_dst_color);
        blend_target.destinationAlphaFactor =
            static_cast<sead::Graphics::BlendFactor>(NVN_BLEND_FUNC_ONE_MINUS_SRC_ALPHA);

        graphics_context.apply(draw_context);

        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(cCloudProgramIndex);
        program = program->getVariation(variation);

        program->activate(draw_context, true);
        utl::VertexAttributeHolder::instance()->getCircleAttribute().activate(draw_context);

        UniformBlock& matrix_block = context.mUniformBlock[layer * 8 + block_index];
        const u64 matrix_addr =
            nvnBufferGetAddress(matrix_block.getBufferObj()) +
            matrix_block.mViewStride * matrix_block.mViewIndex * matrix_block.mStride;
        matrix_block.setUniform(draw_context, reinterpret_cast<u64>(&matrix_addr),
                                program->getUniformBlockLocation(0), 0, matrix_block.mSize);

        UniformBlock& sun_occ_block = context.mUniformBlock[24 + layer];
        const u64 sun_occ_addr =
            nvnBufferGetAddress(sun_occ_block.getBufferObj()) +
            sun_occ_block.mViewStride * sun_occ_block.mViewIndex * sun_occ_block.mStride;
        sun_occ_block.setUniform(draw_context, reinterpret_cast<u64>(&sun_occ_addr),
                                 program->getUniformBlockLocation(1), 0, sun_occ_block.mSize);

        // A blended layer samples two different texture pairs: the base/noise pair and the
        // blend/noise blend pair.
        if (param.mbCloudTexBlend.ref() == 0 || blend_rate < 1.0f) {
            param.mBaseTextureSampler.activate(draw_context, program->getSamplerLocation(0), -1,
                                               false);
            param.mNoiseTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1,
                                                false);

            if (param.mbCloudTexBlend.ref() != 0) {
                param.mNoiseTextureSamplerBlend.activate(draw_context,
                                                         program->getSamplerLocation(2), -1, false);
                param.mSubTextureSampler.activate(draw_context, program->getSamplerLocation(3), -1,
                                                  false);
            }
        } else {
            param.mNoiseTextureSamplerBlend.activate(draw_context, program->getSamplerLocation(0),
                                                     -1, false);
            param.mSubTextureSampler.activate(draw_context, program->getSamplerLocation(1), -1,
                                              false);
        }

        if (param.mUseScatter.ref() && mpTextureSampler)
            mpTextureSampler->activate(draw_context, program->getSamplerLocation(4), -1, false);

        const IndexStream& index_stream = sun_occ ? mSunOccIndexStream : mIndexStream;
        const VertexAttribute& vertex_attribute =
            sun_occ ? mSunOccVertexAttribute : mVertexAttribute;
        vertex_attribute.activate(draw_context);

        if (index_stream.getNumIndices() != 0) {
            NVNcommandBuffer* command_buffer =
                draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
            nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                         static_cast<NVNindexType>(index_stream.getFormat()),
                                         index_stream.getNumIndices(),
                                         nvnBufferGetAddress(index_stream.getBufferObj()));
        }
    }
}

// NON_MATCHING: the same uniform view advance, sampler wrap/mip updates and shader value
// accumulation; the original classifies the atoms of the sampler dirty flags with an extra mask
// of the bit they set, keeps more of the loop state in registers and schedules the double
// conversions and stores differently. Codegen only.
void Cloud::calc() {
    mCalcToggle = 1 - mCalcToggle;

    // The uniform blocks are double buffered: every frame the blocks are pointed at the other
    // view, whose memory was written by the previous updateViewGPU call.
    for (s32 ctx = 0; ctx < mContextNum; ++ctx) {
        Context& context = mpContexts[ctx];
        for (s32 layer = 0; layer < 3; ++layer) {
            UniformBlock* blocks = &context.mUniformBlock[layer * 8];
            for (s32 i = 0; i < 8; ++i) {
                UniformBlock& block = blocks[i];
                block.mViewIndex = mCalcToggle;
                block.mGpuAddr = block.mMemAddr.getAlignmentAddress() +
                                 block.mViewStride * mCalcToggle * block.mStride;
            }

            UniformBlock& sun_occ_block = context.mUniformBlock[24 + layer];
            sun_occ_block.mViewIndex = mCalcToggle;
            sun_occ_block.mGpuAddr =
                sun_occ_block.mMemAddr.getAlignmentAddress() +
                sun_occ_block.mViewStride * mCalcToggle * sun_occ_block.mStride;
        }
    }

    // The base textures repeat, the noise textures mirror; the mip filter follows whether a cloud
    // texture was registered.
    const u8 mip_filter = mIsCloudTextureValid ? 2 : 1;
    for (s32 layer = 0; layer < 3; ++layer) {
        CloudParam& param = mCloudParam[layer];

        param.mBaseTextureSampler.mSamplerObject.mWrapModeS = NVN_WRAP_MODE_REPEAT;
        param.mBaseTextureSampler.setDirtyFlag(2);
        param.mBaseTextureSampler.mSamplerObject.mWrapModeT = NVN_WRAP_MODE_REPEAT;
        param.mBaseTextureSampler.setDirtyFlag(2);

        param.mNoiseTextureSampler.mSamplerObject.mWrapModeS = NVN_WRAP_MODE_MIRRORED_REPEAT;
        param.mNoiseTextureSampler.setDirtyFlag(2);
        param.mNoiseTextureSampler.mSamplerObject.mWrapModeT = NVN_WRAP_MODE_MIRRORED_REPEAT;
        param.mNoiseTextureSampler.setDirtyFlag(2);

        param.mNoiseTextureSamplerBlend.mSamplerObject.mWrapModeS = NVN_WRAP_MODE_REPEAT;
        param.mNoiseTextureSamplerBlend.setDirtyFlag(2);
        param.mNoiseTextureSamplerBlend.mSamplerObject.mWrapModeT = NVN_WRAP_MODE_REPEAT;
        param.mNoiseTextureSamplerBlend.setDirtyFlag(2);

        param.mSubTextureSampler.mSamplerObject.mWrapModeS = NVN_WRAP_MODE_MIRRORED_REPEAT;
        param.mSubTextureSampler.setDirtyFlag(2);
        param.mSubTextureSampler.mSamplerObject.mWrapModeT = NVN_WRAP_MODE_MIRRORED_REPEAT;
        param.mSubTextureSampler.setDirtyFlag(2);

        param.mBaseTextureSampler.mSamplerObject.mMipFilter = mip_filter;
        param.mBaseTextureSampler.setDirtyFlag(4);
        param.mNoiseTextureSampler.mSamplerObject.mMipFilter = mip_filter;
        param.mNoiseTextureSampler.setDirtyFlag(4);
        param.mNoiseTextureSamplerBlend.mSamplerObject.mMipFilter = mip_filter;
        param.mNoiseTextureSamplerBlend.setDirtyFlag(4);
        param.mSubTextureSampler.mSamplerObject.mMipFilter = mip_filter;
        param.mSubTextureSampler.setDirtyFlag(4);
    }

    // The cloud draw parameter scrolls with the cloud texture scale, and every layer accumulates
    // the scrolling noise offsets its shader samples with. The values are reset once they get too
    // far from the origin so the precision stays usable.
    mCloudDrawParam += mCloudTexScale;

    for (s32 layer = 0; layer < 3; ++layer) {
        CloudParam& param = mCloudParam[layer];

        param.mExtraShaderValue[0] += param.mBaseTexScrollSpdX.ref() * mCloudTexScale;
        param.mExtraShaderValue[1] += param.mBaseTexScrollSpdY.ref() * mCloudTexScale;

        const f32 speed_master = param.mNoiseSpeedMaster.ref();
        param.mExtraShaderValue[2] +=
            param.mNoiseSpeed1X.ref() * speed_master * mCloudTexScale * 0.002f;
        param.mExtraShaderValue[3] +=
            param.mNoiseSpeed1Y.ref() * speed_master * mCloudTexScale * 0.002f;
        param.mExtraShaderValue[4] +=
            param.mNoiseSpeed2X.ref() * speed_master * mCloudTexScale * 0.002f;
        param.mExtraShaderValue[5] +=
            param.mNoiseSpeed2Y.ref() * speed_master * mCloudTexScale * 0.002f;

        for (s32 i = 0; i < 6; ++i) {
            if (param.mExtraShaderValue[i] > 300.0 || param.mExtraShaderValue[i] < -300.0)
                param.mExtraShaderValue[i] = 0.0;
        }
    }
}

}  // namespace agl::fx
