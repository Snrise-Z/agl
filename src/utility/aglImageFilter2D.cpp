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

}  // namespace agl::utl
