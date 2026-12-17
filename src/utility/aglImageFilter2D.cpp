#include "utility/aglImageFilter2D.h"

#include "common/aglShaderProgram.h"
#include "detail/aglShaderHolder.h"

namespace agl::utl {

// NON_MATCHING: register allocation and instruction scheduling only; the same shader is looked up,
// the same three uniforms are set behind the same validity check and draw() gets the same
// arguments.
void ImageFilter2D::drawTextureTexCoord(DrawContext* draw_context, const TextureSampler& sampler,
                                        const sead::Viewport& viewport,
                                        const sead::Vector2f& tex_coord, f32 mip_level,
                                        const sead::Vector2f& tex_scale,
                                        const sead::Vector2f& scale, const sead::Vector2f& offset) {
    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(42);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(4);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &viewport);

    uniform = program->getUniform(5);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &mip_level);

    uniform = program->getUniform(6);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 2, &tex_scale);

    draw(draw_context, *program, sampler, viewport, scale, offset);
}

void ImageFilter2D::drawTextureGamma(DrawContext* draw_context, const TextureSampler& sampler,
                                     const sead::Viewport& viewport, f32 gamma,
                                     const sead::Vector2f& scale, const sead::Vector2f& offset) {
    if (gamma == 1.0f) {
        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(2)->getVariation(0);
        program->activate(draw_context, true);
        draw(draw_context, *program, sampler, viewport, scale, offset);
        return;
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(53)->getVariation(0);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(23);
    const f32 gamma_value = gamma;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &gamma_value);

    draw(draw_context, *program, sampler, viewport, scale, offset);
}

void ImageFilter2D::drawTextureGammaQuadTriangle(DrawContext* draw_context,
                                                 const TextureSampler& sampler, f32 gamma) {
    if (gamma == 1.0f) {
        ShaderProgram* program =
            detail::ShaderHolder::instance()->getShaderProgram(2)->getVariation(1);
        program->activate(draw_context, true);
        drawQuadTriangle(draw_context, *program, sampler);
        return;
    }

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(53)->getVariation(1);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(23);
    const f32 gamma_value = gamma;
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &gamma_value);

    drawQuadTriangle(draw_context, *program, sampler);
}

void ImageFilter2D::drawDepthMaskQuadTriangle(DrawContext* draw_context,
                                              const TextureSampler& sampler) {
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(34)->getVariation(1);
    program->activate(draw_context, true);

    drawQuadTriangle(draw_context, *program, sampler);
}

void ImageFilter2D::drawLuminanceQuadTriangle(DrawContext* draw_context,
                                              const TextureSampler& sampler,
                                              const sead::Vector3f& luminance_weight) {
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(35)->getVariation(1);
    program->activate(draw_context, true);

    const sead::Vector4f color(luminance_weight.x, luminance_weight.y, luminance_weight.z, 1.0f);
    UniformLocation* uniform = program->getUniform(8);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 4, &color);

    drawQuadTriangle(draw_context, *program, sampler);
}

void ImageFilter2D::draw2DArrayColorQuadTriangle(DrawContext* draw_context,
                                                 const TextureSampler& sampler, s32 slice) {
    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(27);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(3);
    const f32 slice_index = static_cast<f32>(slice);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &slice_index);

    drawQuadTriangle(draw_context, *program, sampler);
}

void ImageFilter2D::draw2DArrayDepthQuadTriangle(DrawContext* draw_context,
                                                 const TextureSampler& sampler, s32 slice) {
    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(22);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(3);
    const f32 slice_index = static_cast<f32>(slice);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &slice_index);

    drawQuadTriangle(draw_context, *program, sampler);
}

void ImageFilter2D::draw2DMinMaxQuadTriangle(DrawContext* draw_context,
                                             const TextureSampler& sampler, bool is_min,
                                             bool is_depth) {
    s32 shader_index;
    if (is_depth)
        shader_index = is_min ? 23 : 25;
    else
        shader_index = is_min ? 28 : 30;
    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(shader_index);
    program->activate(draw_context, true);

    drawQuadTriangle(draw_context, *program, sampler);
}

void ImageFilter2D::draw2DArrayMinMaxQuadTriangle(DrawContext* draw_context,
                                                  const TextureSampler& sampler, bool is_min,
                                                  bool is_depth, s32 slice) {
    s32 shader_index;
    if (is_depth)
        shader_index = is_min ? 24 : 26;
    else
        shader_index = is_min ? 29 : 31;
    ShaderProgram* program = detail::ShaderHolder::instance()->getShaderProgram(shader_index);
    program->activate(draw_context, true);

    UniformLocation* uniform = program->getUniform(3);
    const f32 slice_index = static_cast<f32>(slice);
    if (uniform->isValid())
        uniform->setUniformNVN(draw_context, 1, &slice_index);

    drawQuadTriangle(draw_context, *program, sampler);
}

}  // namespace agl::utl
