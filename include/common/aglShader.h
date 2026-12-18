#pragma once

#include <basis/seadTypes.h>

namespace agl {

class ShaderCompileInfo;
class ShaderProgramArchive;

class Shader {
    friend class ShaderProgram;

public:
    Shader();

    virtual ~Shader() {}

    virtual s32 getShaderType() const = 0;
    virtual s32 getShaderMode() const;
    virtual s32 getRingItemSize() const;

    void setBinary(const void* shaderBinary);

    const void* getShaderBinary() const { return mShaderBinary; }

private:
    friend class ShaderProgramArchive;
    friend class ShaderProgramEdit;

    const void* mShaderBinary;                // 0x8
    mutable ShaderCompileInfo* mCompileInfo;  // 0x10
    u64 mShaderInfo;                          // 0x18
};

class VertexShader : public Shader {
public:
    s32 getShaderType() const override;
};

class FragmentShader : public Shader {
public:
    s32 getShaderType() const override;
};

class GeometryShader : public Shader {
public:
    s32 getShaderType() const override;
};

class ComputeShader : public Shader {
public:
    s32 getShaderType() const override;
};

}  // namespace agl
