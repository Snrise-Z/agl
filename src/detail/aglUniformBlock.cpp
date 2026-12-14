#include "detail/aglUniformBlock.h"

#include <cstring>
#include <basis/seadNew.h>
#include "common/aglDrawContext.h"
#include "common/aglShaderLocation.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "driver/aglNVNMgr.h"

namespace agl {

namespace {

const UniformBlock::TypeInfo cTypeInfo[] = {
    {1, 1, 4, 0},     // Type_F32
    {1, 1, 4, 0},     // Type_S32
    {1, 1, 4, 0},     // Type_U32
    {1, 1, 4, 0},     // Type_Bool
    {2, 2, 4, 0},     // Type_Vec2
    {3, 4, 4, 0},     // Type_Vec3
    {4, 4, 4, 0},     // Type_Vec4
    {4, 4, 4, 0},     // Type_IVec4
    {8, 8, 8, 0},     // Type_Mat2x4
    {8, 8, 8, 0},     // Type_IMat2x4
    {8, 8, 8, 0},     // Type_UMat2x4
    {12, 12, 12, 0},  // Type_Mat3x4
    {12, 12, 12, 0},  // Type_IMat3x4
    {12, 12, 12, 0},  // Type_UMat3x4
    {16, 16, 16, 0},  // Type_Mat4x4
    {16, 16, 16, 0},  // Type_IMat4x4
    {16, 16, 16, 0},  // Type_UMat4x4
    {1, 1, 4, 0},     // Type_Struct
};

}  // namespace

UniformBlock::UniformBlock()
    : mBuffer(nullptr), mGpuAddr(nullptr), mSize(0), mStride(0), mTotalSize(0), mNumViews(1),
      mViewIndex(0), mFlags(0), mViewStride(1) {}

UniformBlock::~UniformBlock() {
    destroy();
}

void UniformBlock::destroy() {
    if (mFlags & 4) {
        nvnBufferFinalize(&mBufferObj);
        mFlags &= ~4;
    }

    mTotalSize = 0;
    mGpuAddr = nullptr;
    mSize = 0;
    mStride = 0;

    if (mFlags & 1) {
        if (mBuffer->mElements != nullptr)
            operator delete(mBuffer->mElements);
        if (mBuffer != nullptr)
            operator delete(mBuffer);
        mFlags &= ~1;
    }
    mBuffer = nullptr;

    if (mFlags & 2) {
        if (mMemAddr.isValid()) {
            mMemAddr.deleteGPUMemBlock();
            mMemAddr.invalidate();
        }
        mFlags &= ~2;
    }
}

void UniformBlock::startDeclare(s32 num, sead::Heap* heap) {
    mBuffer = new (heap, 8) Declaration;
    mBuffer->mElements = new (heap, 8) Element[num];
    mBuffer->mMaxNum = static_cast<u16>(num);
    mBuffer->mNum = 0;

    mFlags |= 1;
    mSize = 0;
    mStride = 0;
}

// NON_MATCHING: identical logic; only instruction scheduling and register allocation differ.
void UniformBlock::declare_(Type type, s32 count, u64 size, u64 alignment) {
    Declaration* decl = mBuffer;
    Element* elem = &decl->mElements[decl->mNum];

    elem->mType = static_cast<u8>(type);
    elem->mCount = static_cast<u32>(count);

    u32 alignWords;
    if (type == Type_Struct) {
        elem->mStride = static_cast<u16>(size >> 2);
        alignWords = static_cast<u32>(alignment >> 2);
    } else if (count == 1) {
        elem->mStride = cTypeInfo[static_cast<u8>(type)].mNumWords;
        alignWords = cTypeInfo[static_cast<u8>(type)].mAlignWords;
    } else {
        elem->mStride = static_cast<u8>(getStrideArray_(static_cast<u8>(type)));
        alignWords = elem->mStride;
    }

    const u32 align = alignWords * 4;
    mSize = (mSize + align - 1) & -align;
    elem->mOffset = static_cast<u16>(mSize);
    mSize += elem->mStride * elem->mCount * 4;

    if (++mBuffer->mNum == mBuffer->mMaxNum)
        mSize = (mSize + 31) & ~31u;

    mStride = (mSize + getBlockAlignment_() - 1) & -getBlockAlignment_();
}

void UniformBlock::declare(const UniformBlock& other) {
    mBuffer = other.mBuffer;
    mSize = other.mSize;
    mStride = other.mStride;
    mFlags &= ~1;
}

// NON_MATCHING: identical logic; the buffer size expression is scheduled differently and the
// registers are allocated differently.
void UniformBlock::create(sead::Heap* heap, s32 numViews, s32 viewStride) {
    const s32 size = static_cast<s32>(((mSize + getBlockAlignment_() - 1) & -getBlockAlignment_()) +
                                      mStride * (numViews * viewStride - 1));

    GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
    block->allocBuffer_(static_cast<u64>(size), heap, getBlockAlignment_(),
                        MemoryAttribute::CpuUncached);

    GPUMemAddrBase addr(*block, 0);
    mFlags |= 2;

    setBuffer(GPUMemVoidAddr{addr.mMemoryPool, static_cast<u32>(addr.mAlignmentAddr),
                             reinterpret_cast<u64>(addr.mMemoryBlock)},
              numViews, viewStride);
}

// NON_MATCHING: identical logic; the store/load scheduling and register allocation differ.
void UniformBlock::setBuffer(GPUMemVoidAddr addr, s32 numViews, s32 viewStride) {
    mNumViews = static_cast<u8>(numViews);
    mMemAddr.mAlignmentAddr = static_cast<int>(addr.mAlignmentAddr);
    mMemAddr.mMemoryPool = static_cast<detail::MemoryPool*>(addr.mMemoryPool);
    mMemAddr.mMemoryBlock = reinterpret_cast<GPUMemBlockBase*>(addr.mAddress);
    mViewStride = static_cast<u16>(viewStride);

    if (mBuffer != nullptr) {
        mTotalSize = ((mSize + getBlockAlignment_() - 1) & -getBlockAlignment_()) +
                     mStride * (numViews * viewStride - 1);
    }

    if (mMemAddr.isValid()) {
        if (mFlags & 4)
            nvnBufferFinalize(&mBufferObj);

        NVNbufferBuilder builder;
        nvnBufferBuilderSetDevice(&builder, driver::GraphicsDriverMgr::instance()->getNVNDevice());
        nvnBufferBuilderSetDefaults(&builder);
        nvnBufferBuilderSetStorage(
            &builder, reinterpret_cast<NVNmemoryPool*>(mMemAddr.mMemoryPool),
            static_cast<ptrdiff_t>(static_cast<u32>(mMemAddr.mAlignmentAddr)), mTotalSize);
        nvnBufferInitialize(&mBufferObj, &builder);
        mFlags |= 4;
    }

    mViewIndex = 0;

    void* mapped = nullptr;
    if (mMemAddr.isValid())
        mapped = nvnMemoryPoolMap(reinterpret_cast<NVNmemoryPool*>(mMemAddr.mMemoryPool));

    mGpuAddr = static_cast<u8*>(mapped) + static_cast<u32>(mMemAddr.mAlignmentAddr);
}

void UniformBlock::createDirect(GPUMemVoidAddr addr, u64 size) {
    mSize = static_cast<u32>(size);
    mTotalSize = static_cast<u32>(size);
    setBuffer(GPUMemVoidAddr{addr.mMemoryPool, addr.mAlignmentAddr, addr.mAddress}, 1, 1);
}

// NON_MATCHING: identical logic; the view index fallback is emitted as a conditional select
// instead of a branch, and the registers are allocated differently.
void UniformBlock::copyPartialTo(UniformBlock* dst, s32 srcBegin, s32 srcEnd, s32 dstBegin,
                                 s32 dstEnd, s32 viewIndex, s32 offset) const {
    s32 srcView = viewIndex;
    if (srcView == -1)
        srcView = mViewIndex;

    void* srcPool = mMemAddr.mMemoryPool;
    const u32 srcOffset = mMemAddr.mAlignmentAddr + (mViewStride * srcView + offset) * mStride;
    if (srcPool != nullptr)
        srcPool = nvnMemoryPoolMap(reinterpret_cast<NVNmemoryPool*>(srcPool));

    const Element* srcBeginElem = &mBuffer->mElements[srcBegin];
    const Element* srcEndElem = &mBuffer->mElements[srcEnd];

    u8* src = static_cast<u8*>(srcPool) + srcOffset + srcBeginElem->mOffset;
    u8* srcEndPtr = static_cast<u8*>(srcPool) + srcOffset + srcEndElem->mOffset +
                    srcEndElem->mStride * srcEndElem->mCount * 4;
    const s32 size = static_cast<s32>(srcEndPtr - src);

    s32 dstView = viewIndex;
    if (dstView == -1)
        dstView = dst->mViewIndex;

    void* dstPool = dst->mMemAddr.mMemoryPool;
    const u32 dstOffset =
        dst->mMemAddr.mAlignmentAddr + (dst->mViewStride * dstView + offset) * dst->mStride;
    if (dstPool != nullptr)
        dstPool = nvnMemoryPoolMap(reinterpret_cast<NVNmemoryPool*>(dstPool));

    const Element* dstElem = &dst->mBuffer->mElements[dstBegin];
    u8* dstPtr = static_cast<u8*>(dstPool) + dstOffset + dstElem->mOffset;

    memcpy(dstPtr, src, static_cast<size_t>(size));
}

void UniformBlock::fill(u32 value, s32 viewIndex) {
    const u32 num = mSize / 4;
    if (num == 0)
        return;

    u32* data = reinterpret_cast<u32*>(mGpuAddr + mStride * viewIndex);
    for (u32 i = 0; i < num; ++i)
        data[i] = value;
}

// NON_MATCHING: identical logic; the element copy is inlined as a word loop but the outer
// element loop is unrolled by two instead of one, and the registers differ.
void UniformBlock::setData_(void* dst, s32 elemIndex, const void* src, s32 arrayIndex,
                            s32 count) const {
    const Element* elem = &mBuffer->mElements[elemIndex];
    const u8 type = elem->mType;
    const u32 stride = getStrideArray_(type);

    if (count < 1)
        return;

    const u32 numWords = cTypeInfo[type].mNumWords;
    u8* out = static_cast<u8*>(dst) + elem->mOffset + stride * arrayIndex * 4;
    const u8* in = static_cast<const u8*>(src);
    for (s32 i = 0; i < count; ++i) {
        for (u32 j = 0; j < numWords; ++j)
            reinterpret_cast<u32*>(out)[j] = reinterpret_cast<const u32*>(in)[j];

        in += numWords * 4;
        out += stride * 4;
    }
}

// NON_MATCHING: identical logic; the element copy is inlined as a word loop, but the loop and
// the surrounding code are scheduled and unrolled differently.
void UniformBlock::setDataStruct_(void* dst, s32 elemIndex, const void* src, s32 arrayIndex,
                                  s32 count, u32 size) const {
    verifyStructSize_(size);

    if (count < 1)
        return;

    const u32 numWords = size >> 2;
    if (numWords == 0)
        return;

    const Element* elem = &mBuffer->mElements[elemIndex];
    u8* out = static_cast<u8*>(dst) + elem->mOffset + numWords * arrayIndex * 4;
    const u8* in = static_cast<const u8*>(src);
    for (s32 i = 0; i < count; ++i) {
        for (u32 j = 0; j < numWords; ++j)
            reinterpret_cast<u32*>(out)[j] = reinterpret_cast<const u32*>(in)[j];

        in += numWords * 4;
        out += numWords * 4;
    }
}

void UniformBlock::dcbz(s32 viewIndex) const {
    memset(mGpuAddr + mStride * viewIndex, 0, mSize);
}

// NON_MATCHING: identical logic; the four shader-stage location checks are emitted as separate
// byte comparisons instead of a single word comparison, and the registers differ.
bool UniformBlock::setUniform(DrawContext* drawContext, u64 addr, const ShaderLocation& location,
                              u32 offset, u32 size) const {
    if (location.getLocation(cShaderType_Vertex) == -1 &&
        location.getLocation(cShaderType_Fragment) == -1 &&
        location.getLocation(cShaderType_Geometry) == -1 &&
        location.getLocation(cShaderType_Compute) == -1) {
        return false;
    }

    // The buffer address is passed by pointer; on the NX the GPU addresses are plain addresses.
    const u64 bufferAddr = *reinterpret_cast<const u64*>(addr) + offset;

    NVNcommandBuffer* commandBuffer = drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer;

    for (s32 i = 0; i < cShaderType_Num; ++i) {
        const s8 location_ = location.getLocation(static_cast<ShaderType>(i));
        if (location_ == -1)
            continue;

        bindBufferNVN_(commandBuffer, driver::NVNMgr::getNVNshaderStage(static_cast<ShaderType>(i)),
                       location_, bufferAddr, size);
    }

    return true;
}

void UniformBlock::invalidateGPUCache(DrawContext*, s32) const {}

u32 UniformBlock::getStrideArray_(u8 type) const {
    return cTypeInfo[type].mArrayStrideWords;
}

u32 UniformBlock::getBlockAlignment_() const {
    return 0x100;
}

u32 UniformBlock::getBlockSizeMax_() const {
    return 0x10000;
}

void UniformBlock::verifyStructSize_(u32) const {}

void UniformBlock::bindBufferNVN_(NVNcommandBuffer* commandBuffer, NVNshaderStage stage,
                                  s32 location, u64 addr, u64 size) const {
    nvnCommandBufferBindUniformBuffer(commandBuffer, stage, location, addr, size);
}

}  // namespace agl
