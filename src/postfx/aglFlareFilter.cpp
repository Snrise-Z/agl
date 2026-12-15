#include "postfx/aglFlareFilter.h"

#include "utility/aglParameterObj.h"

namespace agl::pfx {

FlareFilter::Context::Context() {}

FlareFilter::Context::~Context() {}

// NON_MATCHING: the same operations in the same order; only the order in which the compiler
// materialises the two arguments of the inlined NVNtexture_::operator= calls differs.
void FlareFilter::Tex::refer(DrawContext*, const TextureData* texture_data) const {
    const u16 surface_width = texture_data->getWidth();
    const s32 min_height = texture_data->getMinHeight_();
    const u16 surface_height = texture_data->getHeight();
    const bool is_depth = texture_data->isDepthFormat();

    mTextureData = texture_data;
    mIsDepth = is_depth;

    mTextureSampler.applyTextureData(*texture_data);
    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 1;
    mTextureSampler.setDirtyFlag(4);

    const u32 width = surface_width > 1 ? surface_width : 1;
    const u32 height = min_height > surface_height ? min_height : surface_height;

    mRenderBuffer.setRenderTargetColorNullAll();
    mRenderBuffer.setRenderTargetDepth(nullptr);

    if (mIsDepth) {
        mRenderTargetDepth.applyTextureData(*mTextureData);
        mRenderBuffer.setVirtualSize(sead::Vector2f(width, height));
        mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width, height);
        mRenderBuffer.setRenderTargetDepth(&mRenderTargetDepth);
    } else {
        mRenderTargetColor.applyTextureData(*mTextureData);
        mRenderBuffer.setVirtualSize(sead::Vector2f(width, height));
        mRenderBuffer.setPhysicalArea(0.0f, 0.0f, width, height);
        mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);
    }

    mWidth = width;
    mHeight = height;
    mViewport.setByFrameBuffer(mRenderBuffer);
}

namespace {

const s32 cGhostColorNum = 8;

const char* const cGhostColorNames[cGhostColorNum] = {
    "ghost_color_0", "ghost_color_1", "ghost_color_2", "ghost_color_3",
    "ghost_color_4", "ghost_color_5", "ghost_color_6", "ghost_color_7",
};

}  // namespace

FlareFilterParameter::FlareFilterParameter() {}

FlareFilterParameter::~FlareFilterParameter() = default;

// NON_MATCHING: register allocation only; the ghost color buffer setup and initialization are
// the same operations as the original.
void FlareFilterParameter::initialize(utl::IParameterObj* param_obj, sead::Heap* heap) {
    mColor.init(sead::Color4f(1.0f, 1.0f, 1.0f, 0.9f), "color", "全体の色", param_obj);
    mBlurAfterFlare.init(false, "blur_after_flare", "ブラーを最後にする", param_obj);
    mIsEnableThreshold.init(true, "is_enable_threshold", "高輝度バッファを内部生成する", param_obj);
    mThreshold.init(0.5f, "threshold", "高輝度バッファ閾値（輝度）", param_obj);
    mGhostNum.init(6, "ghost_num", "ゴースト数", param_obj);
    mGhostDispersal.init(0.33f, "ghost_dispersal", "ゴースト分離幅", param_obj);

    mGhostColor.tryAllocBuffer(cGhostColorNum, heap);
    utl::Parameter<sead::Color4f>* ghost_color = mGhostColor.getBufferPtr();
    const char* const* ghost_color_name = cGhostColorNames;
    for (s32 i = mGhostColor.size(); i != 0; i--) {
        ghost_color->init(sead::Color4f::cWhite, *ghost_color_name, *ghost_color_name, param_obj);
        ghost_color++;
        ghost_color_name++;
    }

    mIsEnableHalo.init(true, "is_enable_halo", "ハロ有効", param_obj);
    mHaloWidth.init(0.56f, "halo_width", "ハロ位置", param_obj);
    mHaloColor.init(sead::Color4f::cWhite, "halo_color", "ハロ色", param_obj);
    mIsEnableChromaDistortion.init(true, "is_enable_chroma_distortion", "色収差有効", param_obj);
    mChromaDistortion.init(sead::Vector3f(-0.01f, 0.01f, 0.03f), "chroma_distortion",
                           "色収差（ XYZ が RGB に対応）", param_obj);
    mChromaDistortionScale.init(-2.8f, "chroma_distortion_scale", "色収差スケール", param_obj);
}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the flare filter in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::FlareFilter,
                                                agl::pfx::FlareFilterParameter>;
