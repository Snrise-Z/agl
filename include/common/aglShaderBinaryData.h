#pragma once

#include <basis/seadTypes.h>

#include "common/aglShaderBinaryElement.h"
#include "common/aglShaderBinarySymbol.h"

namespace agl {

// Header of a compiled shader binary, followed by the reflected symbols of the shader. The binary
// is packed, so the pointers are not naturally aligned.
struct ShaderBinaryData {
    u64 mCodeOffset;                           // 0x00
    u32 _8;                                    // 0x08
    const void* mControl;                      // 0x0c
    u32 mNumUniformBlocks;                     // 0x14
    ShaderBinarySymbol* mUniformBlocks;        // 0x18
    u32 mNumShaderStorageBlocks;               // 0x20
    ShaderBinarySymbol* mShaderStorageBlocks;  // 0x24
    u32 mNumAttributes;                        // 0x2c
    ShaderBinaryElement* mAttributes;          // 0x30
    u32 mNumUniforms;                          // 0x38
    ShaderBinaryElement* mUniforms;            // 0x3c
    u32 mNumSamplers;                          // 0x44
    ShaderBinaryElement* mSamplers;            // 0x48
    u32 mNumImages;                            // 0x50
    ShaderBinaryElement* mImages;              // 0x54
} __attribute__((packed));

}  // namespace agl
