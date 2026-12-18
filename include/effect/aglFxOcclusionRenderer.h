#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "KingSystem/Graphics/aglViewFrustumCulling.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"

namespace sead {
class Heap;
}

namespace agl::fx {

/// Renders the occlusion rate of an occluded effect (OfxLensFlare): the occlusion volume of every
/// view is drawn as a point list into a small float render target, and the two rates the shader
/// accumulates are read back from the CPU side of the image.
class OcclusionRenderer : public sead::hostio::Node {
public:
    /// One vertex of the sample ring the occlusion volume is drawn with.
    struct OcclVtx {
        /// The parameter along the ring, from 0 to 1.
        f32 mParam;  // 0x0
        /// The sine of the angle of the vertex.
        f32 mSin;  // 0x4
        /// The cosine of the angle of the vertex.
        f32 mCos;  // 0x8
    };
    KSYS_CHECK_SIZE_NX150(OcclVtx, 0xc);

    /// One colour target of a context: the texture the occlusion volume is drawn into, the GPU
    /// memory that holds its image, the sampler that reads it back and the render target the
    /// texture is drawn into.
    class ColorTarget {
    public:
        /* 0x000 */ TextureData* mTextureData = nullptr;
        /* 0x008 */ GPUMemAddrBase mImageMemAddr;
        /* 0x020 */ TextureSampler mSampler;
        /* 0x190 */ RenderTargetColor mRenderTargetColor;
    };
    KSYS_CHECK_SIZE_NX150(ColorTarget, 0x308);

    /// The state of one occlusion render pass.
    class Context {
    public:
        /// The uniform block the occlusion shader reads.
        /* 0x000 */ UniformBlock mUniformBlock;

        /// The matrices and vectors the occlusion volume is built from; not decompiled yet.
        /* 0x078 */ u8 _078[0xa0];

        // The default member initializers below reproduce the element initialization the original
        // emits when it allocates a buffer of contexts (see the explicit Buffer<Context>
        // instantiation in seadBuffer.cpp): the four matrix columns are set to the unit vectors
        // and the scalar shader data to zero.

        /// The four columns of the matrix the sample ring is transformed with.
        /* 0x118 */ sead::Vector4f mCol0 = sead::Vector4f::ex;
        /* 0x128 */ sead::Vector4f mCol1 = sead::Vector4f::ey;
        /* 0x138 */ sead::Vector4f mCol2 = sead::Vector4f::ez;
        /* 0x148 */ sead::Vector4f mCol3 = sead::Vector4f::ew;

        /// The scalar shader data the occlusion volume is built from.
        /* 0x158 */ f32 mAngleSin = 0.0f;
        /* 0x15c */ f32 mAngleCos = 0.0f;
        /* 0x160 */ f32 mHalfDistance = 0.0f;
        /* 0x164 */ f32 mCoreRadiusRate = 0.0f;
        /* 0x168 */ f32 mWeightRate = 0.0f;
        /* 0x16c */ f32 mInvSampleNum = 0.0f;
        /* 0x170 */ f32 mInvCoreSampleNum = 0.0f;

        /// The occlusion position the effect gives the pass.
        /* 0x174 */ sead::Vector3f mOcclusionPos;
        /// The centre of the occlusion sphere, which is the occlusion position plus the renderer's
        /// offset.
        /* 0x180 */ sead::Vector3f mSpherePos;

        /// The frustum of the view the pass renders.
        /* 0x18c */ cull::ViewFrustumCulling mFrustumCulling;

        /// The sampler the occlusion shader reads the depth buffer with.
        /* 0x3c8 */ TextureSampler mSampler;

        /// The viewport and frame buffer the pass renders into.
        /* 0x538 */ sead::Viewport mViewport;
        /* 0x560 */ RenderBuffer mRenderBuffer;

        /// The colour targets the render buffer holds.
        /* 0x5c8 */ s32 mNum = 0;
        /* 0x5cc */ u8 _5cc[0x04];
        /* 0x5d0 */ ColorTarget* mTargets = nullptr;
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x5d8);

    /// The vertex and index stream of one occlusion sample ring.
    class OcclVtxStream {
    public:
        void create(s32 num, s32 subdivision_num, f32 angle);

        /// The number of vertices the ring is sized for; initialize() sets it.
        /* 0x000 */ s32 mNum;
        /// The weight the vertices of create() are normalized with.
        /* 0x004 */ f32 mNorm;
        /* 0x008 */ VertexAttribute mVertexAttribute;
        /* 0x1e8 */ GPUMemBlock<OcclVtx> mVertexMemBlock;
        /* 0x220 */ VertexBuffer mVertexBuffer;
        /* 0x340 */ GPUMemBlock<u16> mIndexMemBlock;
        /* 0x378 */ IndexStream mIndexStream;
    };
    KSYS_CHECK_SIZE_NX150(OcclVtxStream, 0x3d8);

    /// The vertex and index stream of the single point the occlusion targets are cleared with.
    class ClearBufVtxStream {
    public:
        void initialize(sead::Heap* heap);

        /* 0x000 */ VertexAttribute mVertexAttribute;
        /* 0x1e0 */ GPUMemBlock<u32> mVertexMemBlock;
        /* 0x218 */ VertexBuffer mVertexBuffer;
        /* 0x338 */ GPUMemBlock<u16> mIndexMemBlock;
        /* 0x370 */ IndexStream mIndexStream;
    };
    KSYS_CHECK_SIZE_NX150(ClearBufVtxStream, 0x3d0);

    OcclusionRenderer();
    virtual ~OcclusionRenderer();

    /// Creates the occlusion pass state of the given number of views.
    void initialize(s32 num_context, sead::Heap* heap);

    /// Advances the renderer to the next frame: the uniform block view is the other of the two.
    void calc();

    /// The occlusion rate of the given view, which the occlusion shader accumulates in the first
    /// component of the target image.
    f32 getOcclusionRate(s32 index) const;

    /// The occlusion rate of the core of the occlusion volume of the given view, which the
    /// occlusion shader accumulates in the second component of the target image.
    f32 getCoreOcclusionRate(s32 index) const;

    /// The occlusion pass state of every view.
    sead::Buffer<Context> mContexts;  // 0x008
    /// The clear pass graphics state of the two colour targets.
    sead::GraphicsContext mClearGraphicsContext;  // 0x018

    // NOTE: sead::GraphicsContext is 0x78 bytes in this tree while the original's is 0x74, so
    // mDrawGraphicsContext sits 4 bytes and every member after it 8 bytes further along than in
    // the original binary. The offsets below are the ones this tree compiles to; the original
    // binary's offset follows in parentheses. Because the constructor, destructor, initialize()
    // and calc() access these members, they are still undecompiled.

    /// The draw pass graphics state of the two colour targets.
    sead::GraphicsContext mDrawGraphicsContext;  // 0x090 (original: 0x08c)
    /// The page the occlusion target images are registered on for the debug display.
    utl::DebugTexturePage mDebugTexturePage;  // 0x108 (original: 0x100)

    /// Whether the renderer is enabled; calc(), the per-view passes and the debug draw return
    /// immediately while it is clear.
    bool mIsEnable = true;  // 0x348 (original: 0x340)
    /// Whether draw() gives the depth sampler a black border colour instead of a white one.
    bool mIsBorderBlack = true;  // 0x349 (original: 0x341)
    /// The two bits draw() combines into the index of the occlusion shader variation it uses.
    bool mVariationBit0 = false;  // 0x34a (original: 0x342)
    bool mVariationBit1 = false;  // 0x34b (original: 0x343)
    /// Whether the occlusion volume is drawn as a debug point light and built for it.
    bool mIsDebug = false;  // 0x34c (original: 0x344)
    /// The view of the uniform blocks the next updateViewGPU() writes; calc() alternates it.
    s32 mBlockViewIndex = 0;  // 0x350 (original: 0x348)
    /// The offset added to the occlusion position to get the centre of the occlusion sphere.
    sead::Vector3f mOcclusionOffset = sead::Vector3f(40.0f, 0.0f, 0.0f);  // 0x354 (original: 0x34c)
    /// The radius of the occlusion sphere.
    f32 mRadius = 40.0f;  // 0x360 (original: 0x358)
    /// The radius of the core occlusion sphere, which the shader gets as a rate of mRadius.
    f32 mCoreRadius = 10.0f;  // 0x364 (original: 0x35c)
    /// The gain the sample ring is built with.
    f32 mGain = 1.0f;  // 0x368 (original: 0x360)
    /// The number of samples that are summed up for every vertex of the sample ring.
    s32 mSampleNum = 8;  // 0x36c (original: 0x364)
    /// The bias the sample ring is built with.
    f32 mBias = 0.0f;  // 0x370 (original: 0x368)
    /// The angle the sample ring covers, as a multiple of pi.
    f32 mAngle = 2.816f;  // 0x374 (original: 0x36c)
    /// The number of vertices of the sample ring.
    s32 mRingNum = 25;  // 0x378 (original: 0x370)
    /// The vertex and index streams of the occlusion sample ring.
    OcclVtxStream mOcclVtxStream;  // 0x380 (original: 0x378)
    /// The vertex and index streams of the point the occlusion targets are cleared with.
    ClearBufVtxStream mClearBufVtxStream;  // 0x758 (original: 0x750)
};
// The original class is 0xb20 bytes; the 8 extra bytes are the tail of the two 0x78-byte
// sead::GraphicsContext members described above.
KSYS_CHECK_SIZE_NX150(OcclusionRenderer, 0xb28);

}  // namespace agl::fx
