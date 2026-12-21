#include "lght/aglLightMap.h"

#include <heap/seadHeap.h>

#include "KingSystem/Graphics/aglLightMapMgr.h"
#include "detail/aglRootNode.h"
#include "environment/aglLight.h"

namespace agl::lght {

// NON_MATCHING: the same stores, scheduled in a different order; the original's
// sead::hostio::Node also has a name and a meta pointer (the 0x10 bytes at _7e0) that its
// constructor clears, while the sead::hostio::Node of this tree has neither member, so the two
// clears of those fields cannot be written here.
LightMap::LightMap() {
    mRimLightRef.setGroupIndex(env::DirectionalLight::sTypeInfo->id);
}

// NON_MATCHING: the destroyed members are identical; the addresses of the secondary vtables
// stored into the object differ because the original's sead has the hostio virtual functions and
// this tree's does not, and the parameter vtable stores are scheduled in a different order.
LightMap::~LightMap() {
    mObjParam.freeBuffer();
    mMipBlocks.freeBuffer();
    mViews.freeBuffer();
    mSubLightMaps.freeBuffer();
}

// NON_MATCHING: the same instruction sequence with the same values, only the scratch registers
// the compiler picked differ.
void LightMap::initializeTexture_(u32 sphere_size, u32 cube_size) {
    const u16 mgr_flags = mMgr->mFlags;

    // A sub light map renders into the texture of the light map it belongs to unless every light
    // map of the manager renders into a texture of its own.
    if (mParent != nullptr && !(mgr_flags & LightMapMgr::cFlagOwnTexture))
        return;

    // Without a texture of its own a light map shares an array texture with its sub light maps.
    s32 light_map_num = 1;
    bool is_array = false;
    if (!(mgr_flags & LightMapMgr::cFlagOwnTexture)) {
        const s32 sub_light_map_num = mSubLightMaps.size();
        is_array = sub_light_map_num > 0 || (mgr_flags & LightMapMgr::cFlagForceArrayTexture) != 0;
        if (is_array)
            light_map_num = sub_light_map_num + 1;
    }

    const LightMap* root = this;
    while (root->mParent != nullptr)
        root = root->mParent;

    constexpr TextureFormat cFormat = TextureFormat::cTextureFormat_R11_G11_B10_float;
    // The texture declares five mip levels; how many of them the light map renders is decided
    // when the memory is built.
    constexpr s32 cMipLevelNum = 5;

    switch (root->mParamMappingType.ref()) {
    case 0:
        if (is_array) {
            mTextureData.initialize_(TextureType::cTextureType_1D_Array, cFormat, sphere_size,
                                     sphere_size, light_map_num, cMipLevelNum, TextureAttribute(),
                                     MultiSampleType(), true);
        } else {
            mTextureData.initialize_(TextureType::cTextureType_2D, cFormat, sphere_size,
                                     sphere_size, 1, cMipLevelNum, TextureAttribute(),
                                     MultiSampleType(), true);
        }
        break;
    case 1:
        mTextureData.initialize_(TextureType::cTextureType_1D_Array, cFormat, sphere_size,
                                 sphere_size, light_map_num * 2, cMipLevelNum, TextureAttribute(),
                                 MultiSampleType(), true);
        break;
    case 2:
        if (is_array) {
            mTextureData.initializeCubeMapArray(cFormat, cube_size, cube_size, light_map_num,
                                                cMipLevelNum, TextureAttribute());
        } else {
            mTextureData.initialize_(TextureType::cTextureType_CubeMap_Array, cFormat, cube_size,
                                     cube_size, 6, cMipLevelNum, TextureAttribute(),
                                     MultiSampleType(), true);
        }
        break;
    }
}

void LightMap::bindLUT_(s32 index) {
    bool lut_found = false;
    bool lut_mip1_found = false;
    for (s32 i = 0; i < LightMapMgr::cLUTNum; i++) {
        if (!lut_found && mMgr->mLUTs[i].mName.ref() == mObjParam[index].mLutName.ref()) {
            mObjParam[index].mLutNameIndex = static_cast<s8>(i);
            lut_found = true;
        }
        if (!lut_mip1_found && mMgr->mLUTs[i].mName.ref() == mObjParam[index].mLutNameMip1.ref()) {
            mObjParam[index].mLutNameMip1Index = static_cast<s8>(i);
            lut_mip1_found = true;
        }
    }

    if (!lut_found)
        mObjParam[index].mLutNameIndex = -1;
    if (!lut_mip1_found)
        mObjParam[index].mLutNameMip1Index = -1;
}

// NON_MATCHING: the same calls on the same conditions with the same stored values; the compiler
// keeps the slice limits of the face loop in the frame instead of in registers and schedules the
// independent stores in a different order, which also changes the frame size.
u64 LightMap::constructMemory_(GPUMemVoidAddr addr, [[maybe_unused]] u64 size) {
    u64 used_size = 0;

    if (mParent != nullptr && !(mMgr->mFlags & LightMapMgr::cFlagOwnTexture)) {
        // A sub light map renders into the texture of the light map it belongs to.
        mTextureData = mParent->mTextureData;
    } else {
        // The image goes to the start of the memory, the mip data behind it, both at the
        // alignment the texture needs.
        GPUMemAddrBase gpu_addr(addr);
        gpu_addr.roundUp(mTextureData.getAlignment());
        mTextureData.setImagePtr(gpu_addr.getVoidAddr(), 0);

        gpu_addr = GPUMemAddrBase(gpu_addr, mTextureData.mSurface.mStorageSize);
        gpu_addr.roundUp(mTextureData.getAlignment());
        mTextureData.setMipPtr(gpu_addr.getVoidAddr());

        used_size = gpu_addr.getVoidAddr().mAlignmentAddr + mTextureData.mSurface.mMipSize -
                    addr.mAlignmentAddr;
    }

    const LightMap* root = this;
    while (root->mParent != nullptr)
        root = root->mParent;

    // The number of mip levels the light map is rendered with, selected by the lighting hint.
    s32 mip_level_num;
    switch (root->mParamLightingHint.ref()) {
    case 0:
        mip_level_num = 1 + (mFlags & cFlagMipLevel1);
        break;
    case 1:
        mip_level_num = 3;
        break;
    case 2:
        mip_level_num = 5;
        break;
    default:
        mip_level_num = 1;
        break;
    }
    mTextureData.setMipLevelNum_(mip_level_num, true);

    // The number of slices of the light map texture one light map occupies, per mapping type.
    static const s32 cFaceNum[3] = {1, 2, 6};

    const s32 view_num = mViews.size();
    if (view_num != 0) {
        const s32 face_num = cFaceNum[root->mParamMappingType.ref()];

        for (s32 view_index = 0; view_index != view_num; view_index++) {
            View& view = mViews(view_index);
            view.mRenderBuffer.setRenderTargetColorNullAll();
            view.mRenderBuffer.setRenderTargetDepth(nullptr);

            // The light map is rendered into a square view as wide as the texture.
            const f32 view_size =
                static_cast<f32>(sead::Mathu::max(static_cast<u32>(mTextureData.getWidth()), 1u));
            view.mRenderBuffer.setVirtualSize(sead::Vector2f(view_size, view_size));
            view.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, view_size, view_size);

            // Every view has a render target per cube map face, of which the mapping type uses
            // the first face_num.
            for (s32 face = 0; face != 6; face++) {
                RenderTargetColor& target = view.mRenderTargetColor[face];
                // The slice of the light map texture this face renders into, clamped to the last
                // slice the texture has.
                const s32 slice = mSubLightMapIndex * face_num + face;
                const s32 slice_max = sead::Mathi::max(mTextureData.getMinSlice_(),
                                                       static_cast<s32>(mTextureData.getDepth())) -
                                      1;
                target.applyTextureData(mTextureData);
                target.setArraySlice(sead::Mathi::min(slice, slice_max));
                target.setMipLevel(0);

                if (face < face_num)
                    view.mRenderBuffer.setRenderTargetColor(face, &target);
            }
        }
    }

    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = mip_level_num > 1 ? 2 : 0;
    mTextureSampler.setDirtyFlag(4);
    mTextureSampler.applyTextureData(mTextureData);

    mFlags |= cFlagConstructMemory;

    return used_size;
}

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
