#include "utility/aglMultiFilter.h"

#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglDrawContext.h"
#include "common/aglTextureData.h"
#include "detail/aglRootNode.h"
#include "utility/aglImageFilter2D.h"

namespace sead {
// This sead revision only declares ListImpl::moveAfter, so provide it here to keep it inlinable.
inline void ListImpl::moveAfter(ListNode* basis, ListNode* n) {
    n->erase_();
    basis->insertBack_(n);
}
}  // namespace sead

namespace agl::utl {

MultiFilter::MultiFilter()
    : IParameterIO("aglmf", 0),
      mResultSamplerLinear(true, "result_sampler_linear", "結果のテクスチャフィルタをLinearにする",
                           &mParamObj),
      mResultSampler(-1) {
    detail::RootNode::setNodeMeta(this, "Icon=LIGHT");

    mDrawContext.mFormat = agl::TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
    mResultInfo.mFormat = agl::TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
    mDrawContext.mResultTexture = nullptr;
    mDrawContext.mRenderBuffer.setRenderTargetColor(0, &mDrawContext.mRenderTargetColor);
    mDrawContext.mAlphaCompSel = agl::TextureCompSel::cTextureCompSel_One;
    mDrawContext.mCompSelChanged = false;
    mDrawContext.mSrcTexture = nullptr;

    mResultInfo.mWidth = 0;
    mResultInfo.mHeight = 0;
    mResultInfo.mMaxWidth = 0;
    mResultInfo.mMaxHeight = 0;
}

MultiFilter::~MultiFilter() {
    for (s32 type = 0; type < cFilterTypeNum; ++type) {
        for (s32 index = 0; index < cFilterUnitNumPerType; ++index) {
            mFilterUnits[type][index]->destroy();
            mFilterUnits[type][index] = nullptr;
        }
    }

    freeResultTexture();

    if (mDebugTexturePage != nullptr) {
        mDebugTexturePage->cleanUp();
        delete mDebugTexturePage;
        mDebugTexturePage = nullptr;
    }
}

// NON_MATCHING: the outer loop is strength-reduced to the inactive list pointer in the original,
// while here the filter type counter is kept and the arrays are scaled-indexed; the stack frame is
// laid out differently. The same parameter lists, filter units and list entries are created.
void MultiFilter::initialize(sead::Heap* heap, sead::Heap*) {
    for (s32 type = 0; type < cFilterTypeNum; ++type) {
        const auto filter_type = static_cast<MultiFilterUnit::FilterType>(type);
        addList(&mFilterParamLists[type], MultiFilterUnit::getFilterName(filter_type).cstr());

        for (s32 index = 0; index < cFilterUnitNumPerType; ++index) {
            MultiFilterUnit* unit = MultiFilterUnit::create(filter_type, index, heap);
            unit->initialize(this, &mInactiveFilterLists[type], heap);

            sead::FormatFixedSafeString<32> name(
                "%s_%d", MultiFilterUnit::getFilterName(filter_type).cstr(), index);
            mFilterParamLists[type].addList(unit, name);
            mFilterUnits[type][index] = unit;
        }
    }

    mDrawContext.mTextureCache.initialize(0x80, heap);
    addObj(&mParamObj, "mf_root_param");
}

void MultiFilter::setUseTextureAlpha(bool use_texture_alpha) {
    mDrawContext.mAlphaCompSel =
        use_texture_alpha ? TextureCompSel::cTextureCompSel_A : TextureCompSel::cTextureCompSel_One;
}

void MultiFilter::freeResultTexture() const {
    if (mDrawContext.mResultTexture != nullptr) {
        mDrawContext.mTextureCache.free(mDrawContext.mResultTexture);
        mDrawContext.mResultTexture = nullptr;
    }
    mDrawContext.mTextureCache.end();
}

// NON_MATCHING: instruction scheduling and register allocation only; the same result info is
// filled, the same result sampler and active filter units are updated and the same object is
// returned.
const MultiFilterResultInfo& MultiFilter::calcResultInfo(s32 width, s32 height) const {
    if (!mIsEnabled)
        return mResultInfo;

    if ((mActiveFilterList.size() < 1 || mActiveFilterList.front() == nullptr) &&
        !mResultSampler.mEnable.ref())
        return mResultInfo;

    mResultInfo.mFormat = agl::TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm;
    mResultInfo.mWidth = width;
    mResultInfo.mHeight = height;
    mResultInfo.mMaxWidth = width;
    mResultInfo.mMaxHeight = height;

    if (mResultSampler.mEnable.ref()) {
        const MultiFilterUnit* result_sampler = &mResultSampler;
        result_sampler->doCalcResultInfo_(&mResultInfo);
    }

    for (auto it = mActiveFilterList.begin(); it != mActiveFilterList.end(); ++it) {
        MultiFilterUnit* unit = *it;
        if (unit->mEnable.ref())
            unit->doCalcResultInfo_(&mResultInfo);
    }

    return mResultInfo;
}

// NON_MATCHING: instruction scheduling and register allocation only; the same draw context,
// sampler state and filter chain are set up and the same filters are drawn.
void MultiFilter::draw(agl::DrawContext* draw_context, const agl::TextureData& texture) const {
    if (!mIsEnabled)
        return;

    if ((mActiveFilterList.size() < 1 || mActiveFilterList.front() == nullptr) &&
        !mResultSampler.mEnable.ref())
        return;

    if (!mDrawContext.mTextureCache.begin())
        return;

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    mDrawContext.mSrcTexture = const_cast<agl::TextureData*>(&texture);
    mDrawContext.mSampler.setCompSel(TextureCompSel::cTextureCompSel_R,
                                     TextureCompSel::cTextureCompSel_G,
                                     TextureCompSel::cTextureCompSel_B, mDrawContext.mAlphaCompSel);
    mDrawContext.mFormat = texture.getTextureFormat();
    mDrawContext.mCompSelChanged = false;

    mDrawContext.mSampler.mSamplerObject.mMagFilter = 1;
    mDrawContext.mSampler.mSamplerObject.mMinFilter = 1;
    mDrawContext.mSampler.mSamplerObject.mMipFilter = 1;
    mDrawContext.mSampler.setDirtyFlag(4);
    mDrawContext.mSampler.mSamplerObject.mWrapModeS = 7;
    mDrawContext.mSampler.mSamplerObject.mWrapModeT = 7;
    mDrawContext.mSampler.mSamplerObject.mWrapModeR = 7;
    mDrawContext.mSampler.setDirtyFlag(2);

    // The original always formats a debug label for the result texture here.
    s32 index = mResultSampler.mEnable.ref() ? 1 : 0;
    if (mResultSampler.mEnable.ref()) {
        mResultSampler.doDraw_(draw_context, &mDrawContext);
        if (mDrawContext.mResultTexture != nullptr) {
            sead::FormatFixedSafeString<32> name(
                "%d_%s", 1, MultiFilterUnit::getFilterName(mResultSampler.mFilterType).cstr());
        }
    }

    for (auto it = mActiveFilterList.begin(); it != mActiveFilterList.end(); ++it) {
        MultiFilterUnit* unit = *it;
        if (unit->mEnable.ref())
            unit->doDraw_(draw_context, &mDrawContext);

        ++index;
        if (mDrawContext.mResultTexture != nullptr) {
            sead::FormatFixedSafeString<32> name(
                "%d_%s", index, MultiFilterUnit::getFilterName(unit->mFilterType).cstr());
        }
    }

    if (mDrawContext.mResultTexture != nullptr) {
        const bool linear = mResultSamplerLinear.ref();
        mDrawContext.mSampler.applyTextureData(*mDrawContext.mResultTexture);
        mDrawContext.mSampler.mSamplerObject.mMagFilter = linear;
        mDrawContext.mSampler.mSamplerObject.mMinFilter = linear;
        mDrawContext.mSampler.mSamplerObject.mMipFilter = 1;
        mDrawContext.mSampler.setDirtyFlag(4);
    }
}

void MultiFilter::drawDebug(agl::DrawContext* draw_context,
                            const sead::LogicalFrameBuffer& frame_buffer,
                            const sead::Viewport& viewport) const {
    if (!mIsEnabled)
        return;

    if ((mActiveFilterList.size() < 1 || mActiveFilterList.front() == nullptr) &&
        !mResultSampler.mEnable.ref())
        return;

    if (!mIsDebugDraw)
        return;

    if (mDrawContext.mResultTexture == nullptr)
        return;

    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.apply(draw_context);

    viewport.apply(draw_context, frame_buffer);

    agl::TextureSampler sampler(*mDrawContext.mResultTexture);

    const sead::Vector2f& virtual_size = frame_buffer.getVirtualSize();
    const sead::BoundBox2f& physical_area = frame_buffer.getPhysicalArea();
    sead::Vector2f scale(virtual_size.x / (physical_area.getMax().x - physical_area.getMin().x),
                         virtual_size.y / (physical_area.getMax().y - physical_area.getMin().y));

    ImageFilter2D::drawTexture(draw_context, sampler, viewport, scale, sead::Vector2f::zero);
}

bool MultiFilter::preWrite_() const {
    s32 index = 0;
    for (auto it = mActiveFilterList.begin(); it != mActiveFilterList.end(); ++it) {
        MultiFilterUnit* unit = *it;
        unit->mSaveIndex = index++;
    }
    return true;
}

void MultiFilter::postRead_() {
    for (auto it = mActiveFilterList.robustBegin(); it != mActiveFilterList.robustEnd(); ++it) {
        MultiFilterUnit* unit = it->mData;
        if (!unit->mActive.ref())
            unit->inactivate();
    }

    for (s32 type = 0; type < cFilterTypeNum; ++type) {
        sead::TList<MultiFilterUnit*>& list = mInactiveFilterLists[type];
        for (auto it = list.robustBegin(); it != list.robustEnd(); ++it) {
            MultiFilterUnit* unit = it->mData;
            if (unit->mActive.ref())
                unit->activate();
        }
    }

    // Restore the order the active filters were saved in by insertion-sorting the list on the
    // saved index. The sentinel sits at the start of the list object.
    if (mActiveFilterList.size() < 2)
        return;

    using Node = sead::TListNode<MultiFilterUnit*>;
    Node* const end = reinterpret_cast<Node*>(&mActiveFilterList);
    for (Node* node = mActiveFilterList.nth(1); node != end;) {
        Node* next = static_cast<Node*>(node->next());
        Node* prev = static_cast<Node*>(node->prev());
        if (prev->mData->mSaveIndex.ref() > node->mData->mSaveIndex.ref()) {
            Node* pos = static_cast<Node*>(prev->prev());
            while (pos != end && pos->mData->mSaveIndex.ref() > node->mData->mSaveIndex.ref())
                pos = static_cast<Node*>(pos->prev());
            mActiveFilterList.moveAfter(pos, node);
        }
        node = next;
    }
}

}  // namespace agl::utl
