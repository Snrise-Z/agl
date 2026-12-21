#pragma once

#include "common/aglResCommon.h"
#include "common/aglShaderEnum.h"

namespace agl {

// A uniform block of a shader program resource. The uniforms the block declares follow the name
// as a nested symbol array, so the entries are packed rather than aligned.
struct ResShaderSymbolData {
    s32 mSize;     // 0x00
    s32 mIndex;    // 0x04: binding index of a uniform block, location of a uniform
    u32 mNameLen;  // 0x08: length of the name, the nested symbol array follows it
    // char mName[];
};
static_assert(sizeof(ResShaderSymbolData) == 0xc, "agl::ResShaderSymbolData size mismatch");

class ResShaderSymbolArray;

class ResShaderSymbol : public ResCommon<ResShaderSymbolData> {
public:
    using ResCommon::ResCommon;

    const char* getName() const { return reinterpret_cast<const char*>(ptr() + 1); }

    /// The binding index of a uniform block, or the location of a uniform of a block.
    s32 getIndex() const { return ref().mIndex; }

    /// The uniforms a uniform block declares.
    ResShaderSymbolArray getUniformArray() const;
};

class ResShaderSymbolArray : public ResArray<ResShaderSymbol> {
public:
    using ResArray::ResArray;
};

using ResShaderSymbolArrayData = ResShaderSymbolArray::DataType;
static_assert(sizeof(ResShaderSymbolArrayData) == 8, "agl::ResShaderSymbolArrayData size mismatch");

inline ResShaderSymbolArray ResShaderSymbol::getUniformArray() const {
    return reinterpret_cast<const ResShaderSymbolArrayData*>(
        reinterpret_cast<uintptr_t>(getName()) + ref().mNameLen);
}

}  // namespace agl
