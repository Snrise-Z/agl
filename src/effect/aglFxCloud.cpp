#include "effect/aglFxCloud.h"

#include <basis/seadNew.h>
#include <math/seadMathCalcCommon.h>

namespace agl::fx {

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

}  // namespace agl::fx
