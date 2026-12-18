#include "postfx/aglGlareFilter.h"

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "utility/aglParameterObj.h"

static_assert(sizeof(agl::cull::ViewFrustumCulling) == 0x238, "vfc");
static_assert(sizeof(agl::pfx::GlareFilter::Tex) == 0x518, "tex");
namespace agl::pfx {

GlareFilterParameter::GlareFilterParameter() {}

GlareFilterParameter::~GlareFilterParameter() = default;

void GlareFilterParameter::initialize(utl::IParameterObj* param_obj, sead::Heap* heap) {
    mGlareType.init(0, "glare_type", "グレア模様の種類", param_obj);
    mIsReduceSeedRender.init(true, "is_reduce_seed_render", "種描画を縮小バッファでやる",
                             param_obj);
    mIsReduceMergeBuf.init(true, "is_reduce_merge_buf", "グレアバッファをさらに縮小でやる",
                           param_obj);
    mIsDepth16.init(true, "is_depth_16", "Depth16", param_obj);
    mMergeIdx.init(1, "merge_idx", "合成する縮小バッファ番号", param_obj);
    mSeedIdx.init(1, "seed_idx", "種描画縮小バッファ番号", param_obj);
    mIsEnableLag.init(false, "is_enable_lag", "残像有効", param_obj);
    mLagDamp.init(0.9f, "lag_damp", "残像の減衰", param_obj);
    mLagColor.init(sead::Color4f(1.0f, 0.9f, 0.8f, 1.0f), "lag_color", "残像の色", param_obj);
    mAnamorphicSpikeIdx.init(6, "anamorphic_spike_idx", "スミアの長さ番号", param_obj);
    mAnamorphicColor.init(sead::Color4f(0.93f, 0.91f, 0.96f, 1.0f), "anamorphic_color", "色",
                          param_obj);
}

void GlareFilter::calc() {}

void GlareFilter::calcGPU() const {}

// NON_MATCHING: the view mask test is folded into a single bitwise test of the mask and the
// selected view instead of testing the mask and the view separately, which saves one instruction;
// the behaviour is the same.
void GlareFilter::calcView(s32 view_index, const cull::ViewFrustumCulling& frustum) {
    if (!mEnable.ref())
        return;
    if (!isViewEnabled(view_index))
        return;

    Context& context = mContexts[view_index];
    static_cast<cull::ViewFrustumCulling&>(context) = frustum;
    context.mIsDirty = false;
}

GlareFilter::Context::Context() {}

GlareFilter::Context::~Context() {}

// NON_MATCHING: the same operations in the same order; only the order in which the compiler
// materialises the two arguments of the inlined NVNtexture_::operator= calls differs.
void GlareFilter::Tex::refer(DrawContext*, const TextureData* texture_data) const {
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

// NON_MATCHING: register allocation and instruction scheduling only; the same allocation call is
// made with the same arguments in the same order.
void GlareFilter::Tex::allocNext(DrawContext* draw_context) const {
    const TextureData* prev = mTextureData;
    mPrevTextureData = prev;

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    TextureData* texture;
    if (mIsReduce) {
        const u16 surface_width = prev->getWidth();
        const TextureFormat format = static_cast<TextureFormat>(
            static_cast<const TextureDataAccessor*>(prev)->mTextureFormat);
        const u32 width = surface_width > 1 ? surface_width : 1;
        const s32 min_height = prev->getMinHeight_();
        const u16 surface_height = prev->getHeight();
        const u32 height = min_height > surface_height ? min_height : surface_height;

        texture = allocator->allocWithoutContext(
            draw_context, sead::SafeString(mName), format, width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    } else {
        const u16 surface_width = prev->getWidth();
        const TextureFormat format = static_cast<TextureFormat>(
            static_cast<const TextureDataAccessor*>(prev)->mTextureFormat);
        const u32 width = surface_width > 1 ? surface_width : 1;
        const s32 min_height = prev->getMinHeight_();
        const u16 surface_height = prev->getHeight();
        const u32 height = min_height > surface_height ? min_height : surface_height;

        texture = allocator->alloc(
            draw_context, sead::SafeString(mName), format, width, height, 1, nullptr,
            static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    }

    mTextureData = nullptr;
    mIsValid = false;
    refer(draw_context, texture);
    mIsValid = true;
}

}  // namespace agl::pfx

// Emits the shared parameter buffer code of the glare filter in this translation unit.
template class agl::utl::ContextParameterBuffer<agl::pfx::GlareFilter,
                                                agl::pfx::GlareFilterParameter>;
