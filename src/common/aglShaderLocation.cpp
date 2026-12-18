#include "common/aglShaderLocation.h"

#include <cstring>

#include "common/aglShaderBinaryData.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderStorageBlockLocation.h"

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
