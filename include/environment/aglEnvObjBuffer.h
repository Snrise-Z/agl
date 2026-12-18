#pragma once

#include <container/seadBuffer.h>
#include <container/seadSafeArray.h>
#include "environment/aglEnvObj.h"

namespace sead {
class Heap;
}

namespace agl::env {

// Number of EnvObj types registered through EnvObj::registClass. The type table of
// EnvObjBuffer is sized with this value.
extern s32 sTypeNum;

class EnvObjBuffer {
public:
    EnvObjBuffer();
    virtual ~EnvObjBuffer();

    class AllocateArg {
    public:
        AllocateArg();
        virtual ~AllocateArg() = default;

        int getCount(int type) const { return mCounts[type]; }
        int getTotal() const { return mTotal; }

        void setContainMax(int type, int count);
        void setContainMax(const TypeInfo* type, int count) { setContainMax(type->id, count); }

    protected:
        sead::SafeArray<int, 0x80> mCounts;
        int mTotal = 0;
    };

    virtual void allocBuffer(const AllocateArg& arg, sead::Heap* heap);
    virtual void freeBuffer();

    s32 searchTypeIndex(s32 type, const sead::SafeString& name) const;
    s32 searchBufferIndex(s32 type, const sead::SafeString& name) const;
    s32 searchType(s32 type) const;
    void sort(s32 type);

    /// Returns the object with the given index among the objects of the given type, or nullptr
    /// when the type has fewer objects.
    EnvObj* getObject(s32 type, s32 index) const {
        const TypeRange& range = mTypeRanges[type];
        if (index >= range.count)
            return nullptr;
        return mObjects.getBufferPtr()[range.begin + index];
    }

protected:
    // The range of objects of one type inside mObjects, built by allocBuffer.
    struct TypeRange {
        u16 begin;  // 0x00
        u16 count;  // 0x02
    };

    u8 _8[0x10] = {};                     // 0x08
    sead::Buffer<TypeRange> mTypeRanges;  // 0x18
    sead::Buffer<EnvObj*> mObjects;       // 0x28
};

}  // namespace agl::env
