#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadListImpl.h>
#include <container/seadPtrArray.h>
#include <gfx/seadColor.h>
#include <gfx/seadGraphicsContext.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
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

    /// The cached state of one environment object the light map renders: the parameters of the
    /// object and the light colour, the direction and the pow the light map draws it with.
    class EnvObjEx {
    public:
        /// The calculation type of the object, as in ObjParam::mCalcType.
        u8 mCalcType = 0;  // 0x00
        /// The LUT ObjParam::mLutName resolved to.
        u8 mLutNameIndex = 0;  // 0x01
        /// The LUT ObjParam::mLutNameMip1 resolved to.
        u8 mLutNameMip1Index = 0;  // 0x02
        /// Bit 0 enables the first mip level of the light map, bit 1 the second one.
        u8 mEnableMip = 0;                              // 0x03
        u8 _4[4];                                       // 0x04
        sead::Color4f mColor0 = sead::Color4f::cBlack;  // 0x08
        sead::Color4f mColor1 = sead::Color4f::cBlack;  // 0x18
        /// mColor0 scaled by ObjParam::mEffect.
        sead::Color4f mScaledColor0 = sead::Color4f::cBlack;  // 0x28
        /// mColor1 scaled by ObjParam::mEffect.
        sead::Color4f mScaledColor1 = sead::Color4f::cBlack;  // 0x38
        /// The direction the light of the object comes from.
        sead::Vector3f mDirection = sead::Vector3f(-1.0f, -1.0f, -1.0f);  // 0x48
        /// The pow the light of the object is applied with.
        f32 mPow = 1.0f;  // 0x54
        /// The pow the light of the object is applied with at the highest mip level. Only the
        /// apply of the object writes it, so it starts out as whatever the memory held.
        f32 mPowMipMax;  // 0x58
    };
    KSYS_CHECK_SIZE_NX150(EnvObjEx, 0x5c);

    /// The resources a light map draws itself with. The graphics contexts and the normal maps are
    /// indexed by the mapping type of the light map.
    class DrawArg {
    public:
        const sead::GraphicsContext* mGraphicsContexts;  // 0x00
        /// The sampler of the normal map of each mapping type: the sphere normal map for the first
        /// two mapping types and the cube normal map for the cube mapping type.
        const TextureSampler* mNormalMapSamplers[3];  // 0x08
        const TextureSampler* mLUTTextureSampler;     // 0x20
    };
    KSYS_CHECK_SIZE_NX150(DrawArg, 0x28);

    /// State and pending update flags of the light map.
    enum Flag : u8 {
        /// The light map keeps its second mip level when its lighting hint is the default one.
        /// Nothing in the original sets this bit.
        cFlagMipLevel1 = 1 << 0,
        /// The light map needs to be rebuilt from its parameters and environment objects.
        cFlagUpdate = 1 << 1,
        /// The light map list of the manager needs to be rebuilt for this light map.
        cFlagConstructList = 1 << 2,
        /// The GPU memory of the light map needs to be reconstructed.
        cFlagConstructMemory = 1 << 3,
        /// The light map data changed and has to be written to the GPU.
        cFlagDataChanged = 1 << 4,
        /// The light map is active, so the manager draws it.
        cFlagActive = 1 << 5,
    };

    /// The maximum number of environment objects a light map renders its light with.
    static constexpr s32 cEnvObjMax = 8;

    LightMap();
    ~LightMap() override;

    void initialize_(s32 index, const LightMapMgr* light_map_mgr,
                     const env::EnvObjBuffer::AllocateArg& arg, s32 num_views, sead::Heap* heap);

    /// Returns the light map index the sub entry \a index maps to. Entry 0 is the light map
    /// itself, the higher entries address its sub light maps.
    s32 getIndex(s32 index) const;

    /// The light map texture sampler; model draw code activates it to read the light map.
    const TextureSampler& getTextureSampler() const { return mTextureSampler; }

    /// Checks the state of the light map and updates the render buffers of its views.
    void update_();

    /// Binds the per-frame data buffer of the light map that has the given index.
    void setCurrentBuffer(s32 buffer_index);

    /// Resolves the LUT names of the parameters of the environment object \a index.
    void bindLUT_(s32 index);
    /// Resolves the LUT names of the parameters of every environment object.
    void bindLUT_();

    /// Writes the per-frame data of the light map to the GPU.
    void updateGPU_() const;

    /// Writes the per-frame data of the light map of the view \a view_index to the GPU.
    void updateViewGPU_(s32 view_index, const sead::Matrix34f& view_mtx) const;

    /// Draws the light map into the light map texture of the view \a view_index.
    void draw_(agl::DrawContext* draw_context, s32 view_index, const DrawArg& arg) const;

    /// Orders two light maps by their priority, then by their light map index.
    static s32 compare(const LightMap* map1, const LightMap* map2);

    /// Initializes the light map texture. \a sphere_size is the edge length the light maps with
    /// the first two mapping types are rendered at, \a cube_size the one of the cube maps.
    void initializeTexture_(u32 sphere_size, u32 cube_size);

    /// Places the light map texture and its render targets in the given GPU memory and returns
    /// the number of bytes it took. The size the manager has left is not used.
    u64 constructMemory_(GPUMemVoidAddr addr, u64 size);

    /// The light map manager that owns this light map.
    const LightMapMgr* mMgr = nullptr;  // 0x170
    LightMap* mParent = nullptr;        // 0x178
    sead::Buffer<View> mViews;          // 0x180
    TextureSampler mTextureSampler;     // 0x190
    TextureData mTextureData;           // 0x300
    /// State and pending update flags of the light map, see Flag.
    u8 mFlags = cFlagUpdate | cFlagConstructList;  // 0x428
    /// The index of this light map inside the manager.
    u8 mLightMapIndex = 0;  // 0x429
    /// The index of this light map among the sub light maps of its parent; 0 when it has none.
    s8 mSubLightMapIndex = 0;  // 0x42a
    /// The number of environment objects the light map took the data of.
    u8 mObjNum = 0;  // 0x42b
    /// The index of the light map the light map named parent_map refers to, or -1.
    s8 mParentMapIndex = -1;  // 0x42c
    /// The index of the light map the light map named copy_map refers to, or -1.
    s8 mCopyMapIndex = -1;  // 0x42d
    u8 _42e[2];             // 0x42e
    /// The cached state of the environment objects the light map renders.
    EnvObjEx mEnvObjEx[cEnvObjMax];  // 0x430
    /// The direction of the light the rim lighting is drawn with.
    sead::Vector3f mRimDirection = sead::Vector3f::ez;  // 0x710
    /// The colour of the light the rim lighting is drawn with.
    sead::Color4f mRimColor = sead::Color4f::cBlack;  // 0x71c
    /// The parameters of the environment objects the light map renders.
    sead::Buffer<ObjParam> mObjParam;  // 0x730
    /// The uniform block with the rim lighting parameters the light map is drawn with.
    UniformBlock mRimBlock;  // 0x740
    /// The uniform blocks of the mip levels the light map is drawn at.
    sead::Buffer<UniformBlock> mMipBlocks;  // 0x7b8
    /// The sub light maps of this light map.
    sead::PtrArray<LightMap> mSubLightMaps;  // 0x7c8
    sead::hostio::Node mNode;                // 0x7d8
    /// The list node the light map manager orders the light map by.
    sead::ListNode mListNode;                     // 0x7e0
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
