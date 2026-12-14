#pragma once

#include <basis/seadTypes.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglShaderLocation.h"

namespace agl {
class DrawContext;
}

namespace nn::gfx {
class ResTexture;
}

namespace nn::g3d {
class MaterialObj;
class ResMaterial;
class ResShadingModel;
class ResShaderProgram;
}  // namespace nn::g3d

namespace agl::g3d {

/// Holds the sampler locations of one shader assignment.
class ModelShaderSampler {
public:
    ModelShaderSampler();

    void bind(const nn::g3d::ResMaterial* material, const nn::g3d::ResShadingModel* shading_model,
              const nn::g3d::ResShaderProgram* shader_program);

    const char* getResSamplerName(int index) const;

    void activate(agl::DrawContext* draw_context, const nn::g3d::MaterialObj* material_obj) const;
    void activate(agl::DrawContext* draw_context, const nn::g3d::MaterialObj* material_obj,
                  const nn::gfx::ResTexture** textures) const;
    void activate(agl::DrawContext* draw_context, const nn::g3d::ResMaterial* material) const;

    bool isEqual(const ModelShaderSampler& other) const;

private:
    static const int cEntryNum = 16;

    /// One sampler of the shader.
    struct Entry {
        agl::ShaderLocation mLocation;         // 0x00
        sead::SafeString mName = "Undefined";  // 0x08
        u8 mSamplerIndex;                      // 0x18
    };
    KSYS_CHECK_SIZE_NX150(Entry, 0x20);

    const nn::g3d::ResMaterial* mResMaterial;  // 0x000
    Entry mEntries[cEntryNum];                 // 0x008
    s32 mNumEntries;                           // 0x208
};
KSYS_CHECK_SIZE_NX150(ModelShaderSampler, 0x210);

}  // namespace agl::g3d
