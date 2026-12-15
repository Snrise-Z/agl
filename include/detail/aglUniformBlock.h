#pragma once

#include <nn/gfx/gfx_Types.h>
#include <nvn/nvn.h>
#include <basis/seadTypes.h>
#include "common/aglGPUCommon.hpp"
#include "common/aglGPUMemAddr.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class ShaderLocation;

class UniformBlock {
public:
    // The layout information of every uniform type: the size of a single element, the alignment
    // it has to be declared at and the stride used when it is declared as an array, all in 32-bit
    // units. Keep the Type values in sync with cTypeInfo in aglUniformBlock.cpp.
    enum Type {
        Type_F32 = 0,
        Type_S32 = 1,
        Type_U32 = 2,
        Type_Bool = 3,
        Type_Vec2 = 4,
        Type_Vec3 = 5,
        Type_Vec4 = 6,
        Type_IVec4 = 7,
        Type_Mat2x4 = 8,
        Type_IMat2x4 = 9,
        Type_UMat2x4 = 10,
        Type_Mat3x4 = 11,
        Type_IMat3x4 = 12,
        Type_UMat3x4 = 13,
        Type_Mat4x4 = 14,
        Type_IMat4x4 = 15,
        Type_UMat4x4 = 16,
        Type_Struct = 17,

        // Name used by the existing gsys light probe code for a four-register vector.
        Type_Mat44 = Type_Vec4,
    };

    // Layout information of one uniform type, in 32-bit units: the size of a single element, the
    // alignment a declaration has to respect and the stride used when the type is declared as an
    // array. Every entry of the table is four bytes long.
    struct TypeInfo {
        u8 mNumWords;
        u8 mAlignWords;
        u8 mArrayStrideWords;
        u8 _3;
    };

    UniformBlock();
    virtual ~UniformBlock();

    void startDeclare(s32 num, sead::Heap* heap);
    void declare_(Type type, s32 count, u64 size, u64 alignment);
    void declare(const UniformBlock& other);
    void create(sead::Heap* heap, s32 numViews, s32 viewStride);
    void setBuffer(GPUMemVoidAddr addr, s32 numViews, s32 viewStride);
    void createDirect(GPUMemVoidAddr addr, u64 size);
    void copyPartialTo(UniformBlock* dst, s32 srcBegin, s32 srcEnd, s32 dstBegin, s32 dstEnd,
                       s32 viewIndex, s32 offset) const;
    void fill(u32 value, s32 viewIndex);
    void setData_(void* dst, s32 elemIndex, const void* src, s32 arrayIndex, s32 count) const;
    void setDataStruct_(void* dst, s32 elemIndex, const void* src, s32 arrayIndex, s32 count,
                        u32 size) const;
    bool setUniform(DrawContext* drawContext, u64 addr, const ShaderLocation& location, u32 offset,
                    u32 size) const;
    void destroy();

    // Zeroes the GPU memory of the given view.
    void dcbz(s32 viewIndex) const;

protected:
    virtual void invalidateGPUCache(DrawContext* drawContext, s32 viewIndex) const;
    virtual u32 getStrideArray_(u8 type) const;
    virtual u32 getBlockAlignment_() const;
    virtual u32 getBlockSizeMax_() const;
    virtual void verifyStructSize_(u32 size) const;
    virtual void bindBufferNVN_(NVNcommandBuffer* commandBuffer, NVNshaderStage stage, s32 location,
                                u64 addr, u64 size) const;

private:
    struct Element {
        u32 mCount;   // 0x0
        u16 mOffset;  // 0x4
        u16 mStride;  // 0x6, in 32-bit units
        u8 mType;     // 0x8
    };
    static_assert(sizeof(Element) == 0xc);

    struct Declaration {
        Element* mElements;  // 0x0
        u16 mMaxNum;         // 0x8
        u16 mNum;            // 0xa
    };
    static_assert(sizeof(Declaration) == 0x10);

public:
    Declaration* mBuffer;     // 0x08
    u8* mGpuAddr;             // 0x10
    u32 mSize;                // 0x18
    u32 mStride;              // 0x1c
    u32 mTotalSize;           // 0x20
    GPUMemAddrBase mMemAddr;  // 0x28
    u8 mNumViews;             // 0x40
    u8 mViewIndex;            // 0x41
    u8 mFlags;                // 0x42
    u16 mViewStride;          // 0x44

    NVNbuffer* getBufferObj() { return &mBufferObj; }
    const NVNbuffer* getBufferObj() const { return &mBufferObj; }

private:
    u8 _46[2];             // 0x46
    NVNbuffer mBufferObj;  // 0x48
};
static_assert(sizeof(UniformBlock) == 0x78);

}  // namespace agl
