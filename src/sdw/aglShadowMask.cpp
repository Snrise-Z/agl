#include "KingSystem/Graphics/aglShadowMask.h"

#include "common/aglGPUMemAddr.h"
#include "utility/aglPrimitiveShape.h"

namespace agl::sdw {

namespace {

// sead::Matrix44CalcCommon::multiply is not inlined by this compiler even though the original
// inlines it, so reproduce the concatenation used to build the model matrix here and let it be
// inlined. The maths is the same as sead's Matrix44CalcCommon<f32>::multiply.
KSYS_ALWAYS_INLINE void concatMtx(sead::Matrix44f& o, const sead::Matrix44f& a,
                                  const sead::Matrix44f& b) {
    for (s32 i = 0; i < 4; i++) {
        for (s32 j = 0; j < 4; j++)
            o.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] +
                        a.m[i][3] * b.m[3][j];
    }
}

}  // namespace

ShadowMask::ShadowMask()
    : mObjectNumMax(16), mCalcStrength(1.0f), mStrength(1.0f), mSourceNum(8), mFlags(0),
      mCalcFlags(0) {}

ShadowMask::~ShadowMask() {
    mObjects.freeBuffer();

    for (Context& context : mContexts) {
        context.mSphereUniformBlocks.freeBuffer();
        context.mCylinderUniformBlocks.freeBuffer();
    }
    mContexts.freeBuffer();
}

// NON_MATCHING: the default colours and the loop bounds are materialized with a different
// instruction mix (a single paired store of a preloaded constant instead of two stores of values
// loaded from memory) and the register allocation and schedule differ; the allocations,
// declarations, data written and calls are identical and in the same order.
void ShadowMask::initialize(s32 cascade_num, s32 object_num_max, sead::Heap* heap) {
    mObjectNumMax = object_num_max;
    mObjectNum = 0;

    mQuadAttribute.create(1, heap);
    mQuadAttribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getQuadVtxBuffer(), 0);
    mQuadAttribute.setUp();

    mSphereAttribute.create(1, heap);
    mSphereAttribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getSphereVtxBuffer(), 0);
    mSphereAttribute.setUp();

    mCylinderAttribute.create(1, heap);
    mCylinderAttribute.setVertexStream(0, &utl::PrimitiveShape::instance()->getCylinderVtxBuffer(),
                                       0);
    mCylinderAttribute.setUp();

    mObjects.tryAllocBuffer(mObjectNumMax, heap);
    for (s32 i = 0; i < mObjects.size(); i++) {
        Shape& object = mObjects[i];
        object.mPosition.set(0.0f, 0.0f, 0.0f);
        object.mRadius = 100.0f;
        object.mHeight = 0.0f;
        object.mColor = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        object.mScale = 2.0f;
    }

    mSourceObjects.tryAllocBuffer(8, heap);
    for (s32 i = 0; i < mSourceObjects.size(); i++) {
        Shape& source = mSourceObjects[i];
        source.mPosition.set(0.0f, 0.0f, static_cast<f32>(i * -1000));
        source.mRadius = 1000.0f;
        source.mHeight = 0.0f;
        source.mScale = 2.0f;
    }

    mContexts.tryAllocBuffer(cascade_num, heap);
    for (s32 i = 0; i < mContexts.size(); i++) {
        Context& context = mContexts[i];
        context.mRenderBuffer.setRenderTargetColor(0, &context.mRenderTargetColor);
        context.mTempTextureData = nullptr;

        context.mSphereUniformBlocks.tryAllocBuffer(mObjectNumMax, heap);
        for (s32 j = 0; j < mObjectNumMax; j++) {
            if (i == 0 && j == 0) {
                context.mSphereUniformBlocks[j].startDeclare(5, heap);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Vec3, 1, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Bool, 1, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                context.mSphereUniformBlocks[j].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            } else {
                context.mSphereUniformBlocks[j].declare(
                    *mContexts.unsafeGet(0)->mSphereUniformBlocks.unsafeGet(0));
            }
            context.mSphereUniformBlocks[j].create(heap, 1, 1);
        }

        context.mCylinderUniformBlocks.tryAllocBuffer(mObjectNumMax, heap);
        for (s32 j = 0; j < mObjectNumMax; j++) {
            if (i == 0 && j == 0) {
                context.mCylinderUniformBlocks[j].startDeclare(4, heap);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 4, 0, 1);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                context.mCylinderUniformBlocks[j].declare_(UniformBlock::Type_Bool, 1, 0, 1);
            } else {
                context.mCylinderUniformBlocks[j].declare(
                    *mContexts.unsafeGet(0)->mCylinderUniformBlocks.unsafeGet(0));
            }
            context.mCylinderUniformBlocks[j].create(heap, 1, 1);
        }

        context.mScreenUniformBlock.startDeclare(5, heap);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Vec2, 1, 0, 1);
        context.mScreenUniformBlock.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
        context.mScreenUniformBlock.create(heap, 1, 1);
    }

    mDebugTexturePage.setUp(cascade_num, "ShadowMask", heap);
}

void ShadowMask::calc() {
    if (!(mFlags & 1))
        return;

    mCalcStrength = mStrength;
    mObjectNum = 0;

    for (s32 i = 0; i < mSourceNum; i++) {
        const Shape& source = mSourceObjects[i];
        const f32 radius = source.mRadius;
        const f32 height = source.mHeight;
        const f32 scale = source.mScale;
        if (height == 0.0f) {
            if (mObjectNum < mObjectNumMax) {
                const s32 index = mObjectNum++;
                mObjects[index].mType = 0;
                mObjects[index].mPosition = source.mPosition;
                mObjects[index].mRadius = radius;
                mObjects[index].mColor = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
                mObjects[index].mScale = scale;
            }
        } else {
            if (mObjectNum < mObjectNumMax) {
                const s32 index = mObjectNum++;
                mObjects[index].mType = 1;
                mObjects[index].mPosition = source.mPosition;
                mObjects[index].mRadius = radius;
                mObjects[index].mHeight = height;
                mObjects[index].mColor = sead::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
                mObjects[index].mScale = scale;
            }
        }
    }
}

// NON_MATCHING: sead's Matrix44CalcCommon::multiply is not inlined by this compiler (the model
// concatenation is, via concatMtx, but the two view-matrix products are emitted as calls and are
// not vectorized), so the register allocation and schedule differ; the matrices, the position and
// the uniform data written are identical.
void ShadowMask::calcGPUSphere(s32 index, const Context& context, const sead::Matrix34f& mtx34,
                               const sead::Matrix44f& mtx44) const {
    const Shape& object = mObjects[index];
    const f32 radius = object.mRadius;
    const f32 height = object.mType == 1 ? object.mHeight : object.mRadius;

    sead::Matrix44f scale_mtx(radius, 0.0f, 0.0f, 0.0f, 0.0f, height, 0.0f, 0.0f, 0.0f, 0.0f,
                              radius, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    sead::Matrix44f translate_mtx(1.0f, 0.0f, 0.0f, object.mPosition.x, 0.0f, 1.0f, 0.0f,
                                  object.mPosition.y, 0.0f, 0.0f, 1.0f, object.mPosition.z, 0.0f,
                                  0.0f, 0.0f, 1.0f);
    sead::Matrix44f model;
    concatMtx(model, translate_mtx, scale_mtx);
    sead::Matrix44f mtx;
    mtx.setMul(mtx34, model);
    sead::Matrix44f mvp;
    mvp.setMul(mtx44, mtx);

    const UniformBlock& block = context.mSphereUniformBlocks[index];
    block.setData_(block.mGpuAddr, 0, &mvp, 0, 4);

    sead::Vector3f position = mtx34.getTranslation() + mtx34.getBase(0) * object.mPosition.x +
                              mtx34.getBase(1) * object.mPosition.y +
                              mtx34.getBase(2) * object.mPosition.z;
    block.setData_(block.mGpuAddr, 1, &position, 0, 1);

    f32 param;
    if (radius > 0.0f)
        param = 1.0f / (radius * 0.5f);
    else
        param = 1000000.0f;
    block.setData_(block.mGpuAddr, 2, &param, 0, 1);

    block.setData_(block.mGpuAddr, 3, &object.mColor, 0, 1);

    f32 scale = object.mScale;
    block.setData_(block.mGpuAddr, 4, &scale, 0, 1);

    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);
}

// NON_MATCHING: sead's Matrix44CalcCommon::multiply is not inlined by this compiler (the model
// concatenation is, via concatMtx, but the two view-matrix products are emitted as calls and are
// not vectorized), so the register allocation and schedule differ; the matrices, the inverted
// matrix and the uniform data written are identical.
void ShadowMask::calcGPUCylinder(s32 index, const Context& context, const sead::Matrix34f& mtx34,
                                 const sead::Matrix44f& mtx44) const {
    const Shape& object = mObjects[index];

    sead::Matrix44f scale_mtx(object.mRadius, 0.0f, 0.0f, 0.0f, 0.0f, object.mHeight, 0.0f, 0.0f,
                              0.0f, 0.0f, object.mRadius, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    sead::Matrix44f translate_mtx(1.0f, 0.0f, 0.0f, object.mPosition.x, 0.0f, 1.0f, 0.0f,
                                  object.mPosition.y, 0.0f, 0.0f, 1.0f, object.mPosition.z, 0.0f,
                                  0.0f, 0.0f, 1.0f);
    sead::Matrix44f model;
    concatMtx(model, translate_mtx, scale_mtx);
    sead::Matrix44f mtx;
    mtx.setMul(mtx34, model);
    sead::Matrix44f mvp;
    mvp.setMul(mtx44, mtx);

    const UniformBlock& block = context.mCylinderUniformBlocks[index];
    block.setData_(block.mGpuAddr, 0, &mvp, 0, 4);

    sead::Matrix44f invMtx;
    invMtx.setInverse(mtx);
    block.setData_(block.mGpuAddr, 1, &invMtx, 0, 4);

    block.setData_(block.mGpuAddr, 2, &object.mColor, 0, 1);

    f32 scale = object.mScale;
    block.setData_(block.mGpuAddr, 3, &scale, 0, 1);

    GPUMemAddrBase addr(block.mMemAddr, block.mViewStride * block.mViewIndex * block.mStride);
    addr.flushCPUCache(block.mSize);
}

}  // namespace agl::sdw
