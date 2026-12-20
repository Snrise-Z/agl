#include "lght/aglLightMap.h"

#include <heap/seadHeap.h>

#include "KingSystem/Graphics/aglLightMapMgr.h"
#include "detail/aglRootNode.h"
#include "environment/aglLight.h"

namespace agl::lght {

// NON_MATCHING: only register allocation and loop counter strength reduction differ; the called
// functions, the conditions and the stored values are identical.
void LightMap::initialize_(s32 index, const LightMapMgr* light_map_mgr,
                           const env::EnvObjBuffer::AllocateArg& arg, s32 num_views,
                           sead::Heap* heap) {
    mLightMapIndex = static_cast<u8>(index);
    mMgr = light_map_mgr;

    // The light maps past the first one copy the uniform block declarations of the first one.
    const LightMap* source = index > 0 ? &light_map_mgr->mLightMaps[0] : this;

    EnvObjSet::allocBuffer(arg, heap);

    mViews.tryAllocBuffer(num_views, heap);

    const s32 view_num = mViews.size();
    if (view_num != 0) {
        if (source == this) {
            for (s32 i = 0; i != view_num; i++) {
                UniformBlock& block = mViews(i).mBlock;
                if (i == 0) {
                    block.startDeclare(2, heap);
                    block.declare_(UniformBlock::Type_Vec4, 1, 0, 1);
                    block.declare_(UniformBlock::Type_Vec4, 8, 0, 1);
                } else {
                    block.declare(mViews(0).mBlock);
                }
                block.create(heap, 2, 1);
            }
        } else {
            for (s32 i = 0; i != view_num; i++) {
                mViews(i).mBlock.declare(source->mViews(0).mBlock);
                mViews(i).mBlock.create(heap, 2, 1);
            }
        }
    }

    if (index == 0) {
        mRimBlock.startDeclare(2, heap);
        mRimBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
        mRimBlock.declare_(UniformBlock::Type_Bool, 1, 0, 1);
    } else {
        mRimBlock.declare(source->mRimBlock);
    }
    mRimBlock.create(heap, 2, 1);

    // The light map texture has at most one uniform block per mip level.
    mMipBlocks.tryAllocBuffer(5, heap);

    const s32 mip_num = mMipBlocks.size();
    if (mip_num != 0) {
        if (source == this) {
            for (s32 i = 0; i != mip_num; i++) {
                UniformBlock& block = mMipBlocks(i);
                if (i == 0) {
                    block.startDeclare(3, heap);
                    block.declare_(UniformBlock::Type_Bool, 8, 0, 1);
                    block.declare_(UniformBlock::Type_Bool, 8, 0, 1);
                    block.declare_(UniformBlock::Type_Vec4, 0x10, 0, 1);
                } else {
                    block.declare(mMipBlocks(0));
                }
                block.create(heap, 2, 1);
            }
        } else {
            for (s32 i = 0; i != mip_num; i++) {
                mMipBlocks(i).declare(source->mMipBlocks(0));
                mMipBlocks(i).create(heap, 2, 1);
            }
        }
    }

    mParamLightingHint.init(0, "lighting_hint", "タイプ", &mSetting);
    mParamHdrEnable.init(false, "hdr_enable", "HDR", &mSetting);
    mRimLightRef.init(sead::SafeString::cEmptyString, "rim_light_ref", "参照", &mSetting);
    mParamRimEnable.init(false, "rim_enable", "有効", &mSetting);
    mParamRimEffect.init(1.0f, "rim_effect", "ライトカラーの影響", &mSetting);
    mParamRimWidth.init(1.0f, "rim_width", "深さ", &mSetting);
    mParamRimAngle.init(1.0f, "rim_angle", "指向性", &mSetting);
    mParamRimPow.init(2.0f, "rim_pow", "絞り", &mSetting);
    mParamParentMap.init(sead::SafeString::cEmptyString, "parent_map", "親ライトマップ", &mSetting);
    mParamCopyMap.init(sead::SafeString::cEmptyString, "copy_map", "コピーライトマップ", &mSetting);
    mParamMappingType.init(0, "mapping_type", "マッピングタイプ", &mSetting);
    mParamPriority.init(mLightMapIndex, "priority", "プライオリティ", &mSetting);

    const s32 obj_num = mObjects.size();
    if (obj_num > 0)
        mObjParam.tryAllocBuffer(obj_num, heap);

    const s32 param_num = mObjParam.size();
    for (s32 i = 0; i != param_num; i++) {
        // Every environment object except the hemisphere light uses the second mip level when the
        // light map is rendered with shadows.
        const bool enable_mip1 = searchType(i) != env::HemisphereLight::sTypeInfo->id;
        ObjParam& param = mObjParam(i);
        env::EnvObjSet::Ref& ref = mRefs[i];

        param.mCalcType.init(0, "calc_type", "計算タイプ", &ref);
        param.mLutName.init(sead::SafeString::cEmptyString, "lut_name", "LUT", &ref);
        param.mLutNameMip1.init(sead::SafeString::cEmptyString, "lut_name_mip1", "LUT_MIP1", &ref);
        param.mEffect.init(1.0f, "effect", "ライトカラーの影響", &ref);
        param.mPow.init(50.0f, "pow", "絞り", &ref);
        param.mPowMipMax.init(2.0f, "pow_mip_max", "絞り(ラフネス最大)", &ref);
        param.mEnableMip0.init(true, "enable_mip0", "通常時有効", &ref);
        param.mEnableMip1.init(enable_mip1, "enable_mip1", "シャドウ時有効", &ref);

        // The first mip levels of the light map use the LUT the manager starts with.
        param.mLutName.ref() = mMgr->mLUTs[0].mName.ref();
        param.mLutNameMip1.ref() = mMgr->mLUTs[0].mName.ref();

        bindLUT_(i);
    }

    mSubLightMaps.allocBuffer(mMgr->mLightMaps.size(), heap, 8);
    mSubLightMaps.clear();

    mName.ref().copy(sead::FormatFixedSafeString<1024>("LightMap%d", mLightMapIndex));

    detail::RootNode::setNodeMeta(this, "Icon=TEXTURE");
    detail::RootNode::setNodeMeta(&mNode, "Icon=FOLDER_BLUE");
}

}  // namespace agl::lght
