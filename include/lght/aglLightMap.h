#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"
#include "environment/aglEnvObjSet.h"
#include "utility/aglParameter.h"

namespace sead {
class Heap;
}

namespace agl::lght {

class LightMapMgr;

/// One light map of the light map manager. A light map is an environment object set that renders
/// its environment objects into the faces of a cube map texture.
class LightMap : public env::EnvObjSet {
public:
    /// The render buffers and the uniform block of one view of the light map.
    class View {
    public:
        RenderBuffer mRenderBuffer;               // 0x000
        RenderTargetColor mRenderTargetColor[6];  // 0x068
        UniformBlock mBlock;                      // 0x938
    };
    KSYS_CHECK_SIZE_NX150(View, 0x9b0);

    /// The parameters of one environment object the light map of the set renders.
    class ObjParam {
    public:
        agl::utl::Parameter<s32> mCalcType;                       // 0x000
        agl::utl::Parameter<f32> mEffect;                         // 0x020
        agl::utl::Parameter<f32> mPow;                            // 0x040
        agl::utl::Parameter<f32> mPowMipMax;                      // 0x060
        agl::utl::Parameter<sead::FixedSafeString<32>> mLutName;  // 0x080
        /// The index of the LUT the name of \a mLutName resolved to, or -1.
        s8 mLutNameIndex;                                             // 0x0d0
        u8 _d1[7];                                                    // 0x0d1
        agl::utl::Parameter<sead::FixedSafeString<32>> mLutNameMip1;  // 0x0d8
        /// The index of the LUT the name of \a mLutNameMip1 resolved to, or -1.
        s8 mLutNameMip1Index;                   // 0x128
        u8 _129[7];                             // 0x129
        agl::utl::Parameter<bool> mEnableMip0;  // 0x130
        agl::utl::Parameter<bool> mEnableMip1;  // 0x150
    };
    KSYS_CHECK_SIZE_NX150(ObjParam, 0x170);

    LightMap();
    ~LightMap() override;

    void initialize_(s32 index, const LightMapMgr* light_map_mgr,
                     const env::EnvObjBuffer::AllocateArg& arg, s32 num_views, sead::Heap* heap);

    /// Returns the light map index the sub entry \a index maps to. Entry 0 is the light map
    /// itself, the higher entries address its sub light maps.
    s32 getIndex(s32 index) const;

    /// The light map texture sampler; model draw code activates it to read the light map.
    const TextureSampler& getTextureSampler() const { return mTextureSampler; }

    /// Resolves the LUT names of the parameters of the environment object \a index.
    void bindLUT_(s32 index);

    /// The light map manager that owns this light map.
    const LightMapMgr* mMgr;         // 0x170
    LightMap* mParent;               // 0x178
    sead::Buffer<View> mViews;       // 0x180
    TextureSampler mTextureSampler;  // 0x190
    TextureData mTextureData;        // 0x300
    u8 mFlags;                       // 0x428
    /// The index of this light map inside the manager.
    u8 mLightMapIndex;  // 0x429
    u8 _42a[6];         // 0x42a
    u8 _430[0x2e0];     // 0x430
    u8 _710[0x20];      // 0x710
    /// The parameters of the environment objects the light map renders.
    sead::Buffer<ObjParam> mObjParam;  // 0x730
    /// The uniform block with the rim lighting parameters the light map is drawn with.
    UniformBlock mRimBlock;  // 0x740
    /// The uniform blocks of the mip levels the light map is drawn at.
    sead::Buffer<UniformBlock> mMipBlocks;  // 0x7b8
    /// The sub light maps of this light map.
    sead::PtrArray<LightMap> mSubLightMaps;       // 0x7c8
    sead::hostio::Node mNode;                     // 0x7d8
    u8 _7e0[0x10];                                // 0x7e0
    agl::utl::Parameter<s32> mParamLightingHint;  // 0x7f0
    agl::utl::Parameter<bool> mParamHdrEnable;    // 0x810
    agl::utl::Parameter<bool> mParamRimEnable;    // 0x830
    agl::utl::Parameter<f32> mParamRimEffect;     // 0x850
    agl::utl::Parameter<f32> mParamRimWidth;      // 0x870
    agl::utl::Parameter<f32> mParamRimPow;        // 0x890
    agl::utl::Parameter<f32> mParamRimAngle;      // 0x8b0
    /// The environment object whose light is used as the rim light.
    env::EnvObj::Index mRimLightRef;                                 // 0x8d0
    agl::utl::Parameter<s32> mParamMappingType;                      // 0x950
    agl::utl::Parameter<sead::FixedSafeString<32>> mParamParentMap;  // 0x970
    agl::utl::Parameter<sead::FixedSafeString<32>> mParamCopyMap;    // 0x9c0
    agl::utl::Parameter<s32> mParamPriority;                         // 0xa10
};
KSYS_CHECK_SIZE_NX150(LightMap, 0xa30);

inline s32 LightMap::getIndex(s32 index) const {
    if (index == 0)
        return mLightMapIndex;
    return mSubLightMaps[index - 1]->mLightMapIndex;
}

}  // namespace agl::lght
