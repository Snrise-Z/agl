#pragma once

#include <prim/seadBitFlag.h>
#include "common/aglGPUCommon.hpp"

namespace agl::detail {

using MemoryPoolDriverBitFlag = sead::BitFlag32;

constexpr s32 VALID_POOL_TYPE_VALUE = -1;
constexpr s32 cGPUAccessMask = 0xF0000000;

class MemoryPoolType : public MemoryPoolDriverBitFlag {
public:
    MemoryPoolType() : MemoryPoolDriverBitFlag() {}
    MemoryPoolType(s32 p_value) : MemoryPoolDriverBitFlag(p_value) {}

    static MemoryPoolType convert(MemoryAttribute attribute);

    bool IsValid() const { return (*this & cValidPoolType) == cValidPoolType; }

    void MarkValid() { *this = *this | cValidPoolType; }

private:
    static const MemoryPoolType cInvalidPoolType;
    static const MemoryPoolType cValidPoolType;
};

}  // namespace agl::detail
