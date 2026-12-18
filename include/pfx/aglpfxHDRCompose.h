#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglTextureData.h"

namespace sead {
class Heap;
class Viewport;
}  // namespace sead

namespace agl {

class DrawContext;

namespace pfx {

/// The pass that composes the HDR image into the final image. It exposes the image with the view's
/// exposure and can mix in the view's bloom, grade it with the color correction table and read the
/// exposure from a texture, depending on what the scene provides in the view's context.
class HDRCompose : public sead::hostio::Node {
public:
    /// One view's worth of the compose pass: the samplers the scene hands to the pass and the
    /// texture coordinate transform the image is sampled with.
    class Context {
    public:
        /// The HDR image the pass reads.
        mutable TextureSampler mTextureSampler;  // 0x000

        /// The texture the exposure is read from; when unset the pass samples a white texture.
        const TextureSampler* mExposureTextureSampler;  // 0x170

        /// The color correction table of the scene; the color correction is skipped when unset.
        const TextureSampler* mColorCorrectionTableSampler;  // 0x178

        /// The bloom of the scene; the bloom is skipped when unset.
        const TextureSampler* mBloomSampler;  // 0x180

        /// The two components of the color correction coefficient uniform, which scale the color
        /// correction lookup.
        sead::Vector2f mColorCorrectionCoeff;  // 0x188

        /// The exposure of the view in stops; the image is multiplied by 2^mExposure.
        f32 mExposure;  // 0x190

        /// The scale the texture coordinates are multiplied with after they are rotated.
        sead::Vector2f mTexCoordScale;  // 0x194

        /// The offset of the point the texture coordinates are rotated around from the center of
        /// the image: the center is at (0.5 + mTexCoordOffset.x, 0.5 - mTexCoordOffset.y).
        sead::Vector2f mTexCoordOffset;  // 0x19c

        /// The rotation of the texture coordinates, in degrees; positive values rotate the
        /// coordinates instead of the image.
        f32 mTexCoordRotation;  // 0x1a4
    };
    KSYS_CHECK_SIZE_NX150(Context, 0x1a8);

    HDRCompose();
    virtual ~HDRCompose();

    /// Allocates the per-view contexts and sets up the debug texture page the scene registers the
    /// compose result with.
    void initialize(s32 context_num, sead::Heap* heap);

    /// Empty in the original; the scene does the calculation while it draws.
    void calc();
    /// Empty in the original; the scene does the calculation while it draws.
    void calcGPU() const;
    /// Empty in the original; the scene does the calculation while it draws.
    void calcGPU(s32 view_index) const;

    /// Composes the given HDR image into the given render buffer.
    void draw(DrawContext* draw_context, s32 view_index, const RenderBuffer& render_buffer,
              const sead::Viewport& viewport, const TextureData& texture_data) const;

    /// The flags the scene sets to select the parts of the pass that are drawn.
    enum Flag : u32 {
        /// The scene's bloom is composed into the image.
        cFlagBloom = 1 << 0,
        /// The scene's color correction table is applied to the image.
        cFlagColorCorrection = 1 << 1,
        /// The scene asks for the first alternative of the compose shader's last variation macro.
        cFlagAlternateVariation = 1 << 2,
        /// The exposure is read from the view's exposure texture.
        cFlagExposureTexture = 1 << 4,
        /// The exposure of the view scales the image.
        cFlagExposure = 1 << 5,
        /// The scene asks for the second alternative of the compose shader's last variation macro.
        cFlagSecondAlternateVariation = 1 << 7,
    };

    /// The per-view contexts.
    sead::Buffer<Context> mContexts;  // 0x08

    /// The value the compose shader's third variation macro is selected with; the scene never
    /// changes it.
    s32 mVariation;  // 0x18

    /// The bloom variation selector of the compose shader: the scene sets it to 1 when its bloom
    /// uses the second final blend mode, and the pass then selects the bloom macro's value
    /// mBloomVariation + 1 instead of its value 1.
    s32 mBloomVariation;  // 0x1c

    /// The last two components of the parameter uniform the pass uploads; the first two are the
    /// exposure multiplier and the constant 1.
    sead::Vector2f mComposeParam;  // 0x20

    /// The flags that select which parts of the pass are drawn; see Flag.
    u32 mFlags;  // 0x28

    /// The page the scene registers the compose result with for the debug drawer.
    utl::DebugTexturePage mDebugTexturePage;  // 0x30
};
KSYS_CHECK_SIZE_NX150(HDRCompose, 0x270);

static_assert(offsetof(HDRCompose, mContexts) == 0x08);
static_assert(offsetof(HDRCompose, mDebugTexturePage) == 0x30);

}  // namespace pfx
}  // namespace agl
