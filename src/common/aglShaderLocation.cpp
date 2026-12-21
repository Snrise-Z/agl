#include "common/aglShaderLocation.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>
#include "common/aglDrawContext.h"
#include "common/aglResShaderSymbol.h"
#include "common/aglShaderBinaryData.h"
#include "common/aglShaderCompileInfo.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderStorageBlockLocation.h"
#include "detail/aglDynamicUniformBlock.h"

namespace agl {

void ShaderLocation::setLocation(s32 location) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        mLocation[i] = location;
    }
}

void ShaderLocation::setLocation(ShaderType type, s32 location) {
    mLocation[type] = location;
}

void ShaderLocation::setRegisterLocation(ShaderType type, s32 location) {
    mRegisterLocation[type != cShaderType_Vertex] = location;
}

// NON_MATCHING: register allocation and instruction scheduling only; the value shared by the three
// exits is kept in a callee-saved register instead of a scratch one, which rematerializes the
// string comparison limit per iteration and spills the counter of the uniform loop. The same
// shader reflections and resource symbols are searched and the same locations are stored.
void UniformLocation::search(const ShaderProgram& program) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        ShaderType type = static_cast<ShaderType>(i);
        if (!program.hasStage(type))
            continue;

        const ShaderBinaryData* shaderBinary =
            reinterpret_cast<const ShaderBinaryData*>(program.getShader(type).getShaderBinary());
        const char* name = getName().cstr();

        // The original hands the matched entry back as a pointer, which is why the entries are
        // tested again after the name comparison.
        for (u64 j = 0; j < shaderBinary->mNumUniforms; j++) {
            if (strcmp(shaderBinary->mUniforms[j].mName, name) == 0) {
                if (&shaderBinary->mUniforms[j]) {
                    mRawLocation = shaderBinary->mUniforms[j].mLocation;
                    return;
                }
                break;
            }
        }
    }

    // A uniform that no shader stage reflects is a member of the register uniform block, whose
    // uniforms the resource of the program declares.
    const ResShaderSymbolArrayData* blockSymbols = program.getUniformBlockSymbols();
    if (!blockSymbols || blockSymbols->mNum == 0) {
        mRawLocation = -1;
        return;
    }

    ResShaderSymbolArray blocks(blockSymbols);
    for (ResShaderSymbolArray::constIterator it = blocks.constBegin(), it_end = blocks.constEnd();
         it != it_end; ++it) {
        ResShaderSymbol block(&*it);
        if (ShaderCompileInfo::getRegitserUniformBlockName() != block.getName())
            continue;

        ResShaderSymbolArray uniforms = block.getUniformArray();
        for (ResShaderSymbolArray::constIterator it2 = uniforms.constBegin(),
                                                 it2_end = uniforms.constEnd();
             it2 != it2_end; ++it2) {
            ResShaderSymbol uniform(&*it2);
            if (getName() == uniform.getName()) {
                mRawLocation = uniform.getIndex();
                return;
            }
        }
    }

    mRawLocation = -1;
}

void UniformLocation::setUniformNVN(DrawContext* draw_context, u32 size, const void* data) const {
    nvnCommandBufferUpdateUniformBuffer(
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer,
        detail::DynamicUniformBlock::instance()->getRegisterUniformBlockAddress(),
        detail::DynamicUniformBlock::instance()->getRegisterUniformBlock().getMemoryBufferSize(),
        mRawLocation, static_cast<size_t>(size) * sizeof(f32), data);
}

static s32 findLocation(const UniformBlockLocation& loc, const ShaderProgram& program,
                        ShaderType type) {
    if (!program.hasStage(type))
        return -1;

    const void* data = program.getShader(type).getShaderBinary();
    if (!data)
        return -1;

    const ShaderBinaryData* shaderBinary = reinterpret_cast<const ShaderBinaryData*>(data);
    const char* name = loc.getName().cstr();

    // The original searches with an inlined helper that hands the matched entry back as a
    // pointer, which is why the entries are tested again after the name comparison.
    for (u32 i = 0; i < shaderBinary->mNumUniformBlocks; i++) {
        if (strcmp(shaderBinary->mUniformBlocks[i].mName, name) == 0) {
            if (&shaderBinary->mUniformBlocks[i])
                return shaderBinary->mUniformBlocks[i].mLocation;
            break;
        }
    }

    return -1;
}

void UniformBlockLocation::search(const ShaderProgram& program) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        ShaderType type = static_cast<ShaderType>(i);
        setLocation(type, findLocation(*this, program, type));
    }
}

static s32 findShaderStorageBlockLocation(const ShaderStorageBlockLocation& loc,
                                          const ShaderProgram& program, ShaderType type) {
    if (!program.hasStage(type))
        return -1;

    const void* data = program.getShader(type).getShaderBinary();
    if (!data)
        return -1;

    const ShaderBinaryData* shaderBinary = reinterpret_cast<const ShaderBinaryData*>(data);
    const char* name = loc.getName().cstr();

    // The original searches with an inlined helper that hands the matched entry back as a
    // pointer, which is why the entries are tested again after the name comparison.
    for (u32 i = 0; i < shaderBinary->mNumShaderStorageBlocks; i++) {
        if (strcmp(shaderBinary->mShaderStorageBlocks[i].mName, name) == 0) {
            if (&shaderBinary->mShaderStorageBlocks[i])
                return shaderBinary->mShaderStorageBlocks[i].mLocation;
            break;
        }
    }

    return -1;
}

void ShaderStorageBlockLocation::search(const ShaderProgram& program) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        ShaderType type = static_cast<ShaderType>(i);
        setLocation(type, findShaderStorageBlockLocation(*this, program, type));
    }
}

static s32 findSamplerLocation(const SamplerLocation& loc, const ShaderProgram& program,
                               ShaderType type) {
    if (!program.hasStage(type))
        return -1;

    const void* data = program.getShader(type).getShaderBinary();
    if (!data)
        return -1;

    const ShaderBinaryData* shaderBinary = reinterpret_cast<const ShaderBinaryData*>(data);
    const char* name = loc.getName().cstr();

    for (u32 i = 0; i < shaderBinary->mNumSamplers; i++) {
        if (strcmp(shaderBinary->mSamplers[i].mName, name) == 0) {
            if (&shaderBinary->mSamplers[i])
                return shaderBinary->mSamplers[i].mLocation;
            break;
        }
    }

    return -1;
}

void SamplerLocation::search(const ShaderProgram& program) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        ShaderType type = static_cast<ShaderType>(i);
        setLocation(type, findSamplerLocation(*this, program, type));
    }
}

static s32 findAttributeLocation(const AttributeLocation& loc, const ShaderProgram& program,
                                 ShaderType type) {
    if (!program.hasStage(type))
        return -1;

    const void* data = program.getShader(type).getShaderBinary();
    if (!data)
        return -1;

    const ShaderBinaryData* shaderBinary = reinterpret_cast<const ShaderBinaryData*>(data);
    const char* name = loc.getName().cstr();

    for (u32 i = 0; i < shaderBinary->mNumAttributes; i++) {
        if (strcmp(shaderBinary->mAttributes[i].mName, name) == 0) {
            if (&shaderBinary->mAttributes[i])
                return shaderBinary->mAttributes[i].mLocation;
            break;
        }
    }

    return -1;
}

AttributeLocation::AttributeLocation(const sead::SafeStringBase<char>& name, s32 location)
    : sead::INamable(name) {
    setLocation(cShaderType_Vertex, location);
}

void AttributeLocation::search(const ShaderProgram& program) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        ShaderType type = static_cast<ShaderType>(i);
        setLocation(type, findAttributeLocation(*this, program, type));
    }
}

static s32 findImageLocation(const ImageLocation& loc, const ShaderProgram& program,
                             ShaderType type) {
    if (!program.hasStage(type))
        return -1;

    const void* data = program.getShader(type).getShaderBinary();
    if (!data)
        return -1;

    const ShaderBinaryData* shaderBinary = reinterpret_cast<const ShaderBinaryData*>(data);
    const char* name = loc.getName().cstr();

    for (u32 i = 0; i < shaderBinary->mNumImages; i++) {
        if (strcmp(shaderBinary->mImages[i].mName, name) == 0) {
            if (&shaderBinary->mImages[i])
                return shaderBinary->mImages[i].mLocation;
            break;
        }
    }

    return -1;
}

void ImageLocation::search(const ShaderProgram& program) {
    for (s32 i = 0; i < cShaderType_Num; ++i) {
        ShaderType type = static_cast<ShaderType>(i);
        setLocation(type, findImageLocation(*this, program, type));
    }
}

}  // namespace agl
