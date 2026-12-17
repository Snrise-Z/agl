#pragma once

#include <basis/seadTypes.h>
#include <math/seadVector.h>

namespace sead {
class Viewport;
}

namespace agl {

class CubeMapFace;
class DrawContext;
class ShaderProgram;
class TextureSampler;

namespace utl {

class ImageFilter2D {
public:
    enum Channel {};
    enum GaussianKernel {};
    enum ReduceScale {
        cReduceScale_1 = 1,
        cReduceScale_2 = 2,
    };
    enum BlurType {
        cBlurType_X = 1,
        cBlurType_Y = 2,
        cBlurType_XY = 3,
        cBlurType_All = 4,
    };
    /// The BC format the compressor shader writes, in the order the shaders are stored in.
    enum TextureCompressType {
        cTextureCompressType_BC1 = 0,
        cTextureCompressType_BC3 = 1,
        cTextureCompressType_BC4 = 2,
        cTextureCompressType_BC4_SNorm = 3,
        cTextureCompressType_BC5 = 4,
        cTextureCompressType_BC5_SNorm = 5,
    };

    static void drawTexture(DrawContext*, const TextureSampler&, const sead::Viewport&,
                            const sead::Vector2f&, const sead::Vector2f&);
    static void draw(DrawContext*, const ShaderProgram&, const TextureSampler&,
                     const sead::Viewport&, const sead::Vector2f&, const sead::Vector2f&);
    static void drawTextureQuadTriangle(DrawContext*, const TextureSampler&);
    static void drawQuadTriangle(DrawContext*, const ShaderProgram&, const TextureSampler&);
    static void drawDepthQuadTriangle(DrawContext*, const TextureSampler&);
    static void drawTextureMipLevel(DrawContext*, const TextureSampler&, const sead::Viewport&, f32,
                                    const sead::Vector2f&, const sead::Vector2f&);
    static void drawTexture2DArray(DrawContext*, const TextureSampler&, const sead::Viewport&, s32,
                                   const sead::Vector2f&, const sead::Vector2f&, f32);
    static void drawTexture3D(DrawContext*, const TextureSampler&, const sead::Viewport&, f32,
                              const sead::Vector2f&, const sead::Vector2f&, f32);
    static void drawTextureCubeArray(DrawContext*, const TextureSampler&, const sead::Viewport&,
                                     s32, CubeMapFace, const sead::Vector2f&, const sead::Vector2f&,
                                     f32);
    static void drawTextureTexCoord(DrawContext*, const TextureSampler&, const sead::Viewport&,
                                    const sead::Vector2f&, f32, const sead::Vector2f&,
                                    const sead::Vector2f&, const sead::Vector2f&);
    static void drawTextureMSAA(DrawContext*, const TextureSampler&, const sead::Viewport&,
                                const sead::Vector2f&, const sead::Vector2f&);
    static void drawReduce(DrawContext*, const TextureSampler&, const sead::Viewport&, ReduceScale,
                           f32, const sead::Vector2f&);
    static void drawBlur(DrawContext*, const TextureSampler&, const sead::Viewport&, BlurType,
                         const sead::Vector2f&, const sead::Vector2f&, const sead::Vector2f&);
    static void drawGaussian(DrawContext*, const TextureSampler&, const sead::Viewport&,
                             GaussianKernel, bool, bool, const sead::Vector2f&);
    static void drawColorDrift(DrawContext*, const TextureSampler&, const sead::Viewport&,
                               const sead::Vector2f&, const sead::Vector2f&, const sead::Vector2f&,
                               const sead::Vector2f&, const sead::Vector2f&);
    static void drawNV12DecordQuadTriangle(DrawContext*, const TextureSampler&,
                                           const TextureSampler&, bool);
    static void drawCubemapGaussian(DrawContext*, const TextureSampler&, u32, u32, BlurType, f32);
    static void drawCubemapGaussian(DrawContext*, const TextureSampler&, u32, u32, u32, BlurType,
                                    f32);
    static void drawCubemapIrradiance(DrawContext*, const TextureSampler&, u32, u32,
                                      const sead::Vector3f&);
    static void drawCubemapIrradiance(DrawContext*, const TextureSampler&, u32, u32, u32,
                                      const sead::Vector3f&);
    static void drawTextureGamma(DrawContext*, const TextureSampler&, const sead::Viewport&, f32,
                                 const sead::Vector2f&, const sead::Vector2f&);
    static void drawTextureGammaQuadTriangle(DrawContext*, const TextureSampler&, f32);
    static void drawDepthMaskQuadTriangle(DrawContext*, const TextureSampler&);
    static void drawLuminanceQuadTriangle(DrawContext*, const TextureSampler&,
                                          const sead::Vector3f&);
    static void drawBC(DrawContext*, const TextureSampler&, u32, u32, TextureCompressType);
    static void drawBCHQ(DrawContext*, const TextureSampler&, u32, u32, TextureCompressType);
    static void draw2DArrayColorQuadTriangle(DrawContext*, const TextureSampler&, s32);
    static void draw2DArrayDepthQuadTriangle(DrawContext*, const TextureSampler&, s32);
    static void draw2DMinMaxQuadTriangle(DrawContext*, const TextureSampler&, bool, bool);
    static void draw2DArrayMinMaxQuadTriangle(DrawContext*, const TextureSampler&, bool, bool, s32);
};

}  // namespace utl
}  // namespace agl
