#pragma once

#include <nn/gfx/gfx_Types.h>
#include <basis/seadTypes.h>
#include <prim/seadSafeString.h>

namespace agl {
class DrawContext;
class ShaderLocation;
class SamplerLocation;
}  // namespace agl

namespace nn::g3d {
class ResShadingModel;
class ResShaderProgram;
}  // namespace nn::g3d

namespace agl::g3d {

/// Helpers for loading and looking up a shading model's shader resources.
class ShaderUtilG3D {
public:
    static void load(DrawContext* draw_context, const ShaderLocation& location,
                     const nn::gfx::TBuffer<nn::gfx::ApiVariationNvn8>& buffer, u64 size,
                     s32 index);

    static void load(DrawContext* draw_context, const ShaderLocation& location,
                     const u32& texture_id, const u32& sampler_id);

    static void searchUniformBlock(ShaderLocation* location,
                                   const nn::g3d::ResShadingModel* shading_model,
                                   const nn::g3d::ResShaderProgram* shader_program,
                                   const sead::SafeStringBase<char>& name);
    static void searchSampler(ShaderLocation* location,
                              const nn::g3d::ResShadingModel* shading_model,
                              const nn::g3d::ResShaderProgram* shader_program,
                              const sead::SafeStringBase<char>& name);
    static void search(SamplerLocation* location, const nn::g3d::ResShadingModel* shading_model,
                       const nn::g3d::ResShaderProgram* shader_program,
                       const sead::SafeStringBase<char>& name);
};

}  // namespace agl::g3d
