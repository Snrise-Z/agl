#include "environment/aglEnvObjBuffer.h"

#include <prim/seadSafeString.hpp>
#include <heap/seadHeap.h>

namespace agl::env {

namespace {

// Orders objects by their name; used to group the objects of one type.
s32 compareEnvObj(EnvObj* const* lhs, EnvObj* const* rhs) {
    if (!*lhs)
        return 1;
    if (!*rhs)
        return -1;
    return (*lhs)->getEnvObjName().compare((*rhs)->getEnvObjName()) < 0 ? -1 : 1;
}

}  // namespace

EnvObjBuffer::EnvObjBuffer() {}

EnvObjBuffer::~EnvObjBuffer() {
    mObjects.freeBuffer();
    mTypeRanges.freeBuffer();
}

void EnvObjBuffer::allocBuffer(const AllocateArg& arg, sead::Heap* heap) {
    mObjects.tryAllocBuffer(arg.getTotal(), heap, 8);
    mTypeRanges.tryAllocBuffer(sTypeNum, heap, 8);

    const u32 typeNum = mTypeRanges.size();
    TypeRange* range = mTypeRanges.getBufferPtr();
    s32 begin = 0;
    for (s32 i = 0; i < typeNum; i++) {
        range[i].begin = begin;
        const u16 count = arg.getCount(i);
        range[i].count = count;
        begin += count;
    }

    const u32 objectNum = mObjects.size();
    EnvObj** objs = mObjects.getBufferPtr();
    for (u32 i = 0; i < objectNum; i++)
        objs[i] = nullptr;
}

void EnvObjBuffer::freeBuffer() {
    mObjects.freeBuffer();
    mTypeRanges.freeBuffer();
}

s32 EnvObjBuffer::searchTypeIndex(s32 type, const sead::SafeString& name) const {
    const s32 index = searchBufferIndex(type, name);
    if (index < 0)
        return -1;
    return index - mTypeRanges[type].begin;
}

s32 EnvObjBuffer::searchBufferIndex(s32 type, const sead::SafeString& name) const {
    const TypeRange& range = mTypeRanges[type];
    u32 begin = range.begin;
    const u32 size = mObjects.size();
    if (size < begin)
        begin = size;
    u32 end = range.begin + range.count;
    if (size < end)
        end = size;

    const EnvObj* const* objs = mObjects.getBufferPtr();
    for (s32 i = begin; i != end; i++) {
        const EnvObj* obj = objs[i];
        if (obj && obj->getEnvObjName() == name)
            return i;
    }
    return -1;
}

s32 EnvObjBuffer::searchType(s32 type) const {
    for (s32 i = 0; i < sTypeNum; i++) {
        const TypeRange& range = mTypeRanges[i];
        if (range.begin <= type && type < range.begin + range.count)
            return i;
    }
    return -1;
}

// NON_MATCHING: sead::Buffer::heapSort in this tree takes the comparator as its last parameter,
// whereas the original's templated overload took it first; only the argument order at the tail
// call differs, the sort itself is the same.
void EnvObjBuffer::sort(s32 type) {
    const TypeRange& range = mTypeRanges[type];
    if (range.count == 0)
        return;
    mObjects.heapSort(range.begin, range.begin + range.count - 1, compareEnvObj);
}

}  // namespace agl::env
