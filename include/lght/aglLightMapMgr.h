#pragma once

#include <cstddef>

#include <environment/aglEnvObjBuffer.h>
#include <utility/aglParameter.h>
#include <utility/aglParameterIO.h>
#include <utility/aglParameterObj.h>
#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadOffsetList.h>
#include <container/seadPtrArray.h>
#include <gfx/seadGraphicsContext.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglTextureData.h"
#include "lght/aglLightMap.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;

namespace env {
class EnvObjMgr;
}  // namespace env

namespace lght {

/// The light map manager.
class LightMapMgr : public agl::utl::IParameterIO, public sead::hostio::Node {
public:
    class CreateArg {
    public:
        CreateArg();
        virtual ~CreateArg();

        u32 mNumViews;            // 0x08
        u32 mLightMapSizeSphere;  // 0x0c
        u32 mLightMapCube;        // 0x10
        u32 mLightMapTotalNum;    // 0x14
        u32 mMaxLightMapObjNum;   // 0x18
        u32 _1c;                  // 0x1c
    };
    KSYS_CHECK_SIZE_NX150(CreateArg, 0x20);

    /// One entry of the light map array: the name the light map parameters refer to it by and the
    /// intensity curve its light is blended with.
    class LUT {
    public:
        agl::utl::Parameter<sead::FixedSafeString<32>> mName;  // 0x00
        agl::utl::ParameterCurve<1u> mIntensity;               // 0x50
    };
    KSYS_CHECK_SIZE_NX150(LUT, 0x100);

    /// The number of LUTs the light map array of the manager holds.
    static constexpr s32 cLUTNum = 0x20;

    /// A texture the manager creates from GPU memory, together with the memory it lives in.
    class TextureResource {
    public:
        ~TextureResource() { mMemAddr.deleteGPUMemBlock(); }

        GPUMemAddrBase mMemAddr;         // 0x00
        u32 mSize = 0;                   // 0x18
        TextureData mTextureData;        // 0x20
        TextureSampler mTextureSampler;  // 0x148
    };
    KSYS_CHECK_SIZE_NX150(TextureResource, 0x2b8);

    /// State flags of the manager, see Flag.
    enum Flag : u16 {
        /// Render the light maps into an array texture even when none of them has sub light maps.
        cFlagForceArrayTexture = 1 << 1,
        /// Every light map renders into its own texture instead of sharing an array texture with
        /// the sub light maps of the light map it belongs to.
        cFlagOwnTexture = 1 << 2,
        /// Rebuild the ordered light map list.
        cFlagConstructList = 1 << 3,
        /// Mark every light map as active during update().
        cFlagMarkLightMaps = 1 << 4,
        /// Rebuild the LUT texture.
        cFlagUpdateLUT = 1 << 5,
        /// Set by constructList_() and cleared by update().
        cFlagListConstructed = 1 << 6,
        /// Map the normal components of the normal maps from [-1, 1] to [0, 1].
        cFlagPackedNormalMap = 1 << 7,
    };

    LightMapMgr();
    ~LightMapMgr() override;

    void initialize(const agl::env::EnvObjBuffer::AllocateArg& arg, const CreateArg& create_arg,
                    agl::env::EnvObjMgr* env_obj_mgr, sead::Heap* heap);
    void update();
    void updateGPU() const;
    void updateViewGPU(s32 view_index, bool force, const sead::Matrix34f& view_mtx) const;
    void draw(agl::DrawContext* draw_context, s32 view_index, bool force) const;
    void postRead_() override;

    /// Returns the light map index of the light map named \a name, or -1 when there is none.
    s32 searchIndex(const sead::SafeString& name) const;

    /// Rebuilds the LUT texture and its sampler from the LUT curves.
    void updateLUT_();
    /// Re-checks the light maps and rebuilds their GPU memory when needed.
    void constructMemory();
    /// Sorts the light maps and resolves their parent indices.
    void constructList_();
    /// Allocates the GPU memory of the light maps.
    void constructMemory_();
    /// Creates the sphere and cube normal map textures the light maps are rendered with.
    void createNormalMap_(s32 sphere_size, s32 cube_size);

    /// The light maps the manager owns.
    sead::Buffer<LightMap> mLightMaps;  // 0x1d8
    /// The light maps that are visible in the current frame.
    sead::PtrArray<LightMap> mActiveLightMaps;  // 0x1e8
    /// The light maps ordered by name; the list node lives at LightMap::mListNode.
    sead::OffsetList<LightMap> mLightMapList;  // 0x1f8
    /// The lookup texture the light maps scale their intensity with.
    TextureResource mLUTTexture;  // 0x210
    /// The normal map the light maps sample their light direction from on a sphere.
    TextureResource mSphereNormalMap;  // 0x4c8
    /// The normal map the light maps sample their light direction from on a cube.
    TextureResource mCubeNormalMap;  // 0x780
    /// The LUTs the light maps of the manager can be assigned to.
    LUT mLUTs[cLUTNum];  // 0xa38
    /// The graphics states the light maps are rendered with.
    sead::GraphicsContext mGraphicsContexts[6];  // 0x2a38
    /// The parameter object that stores the light map array configuration.
    agl::utl::ParameterObj mConfig;  // 0x2cf0
    /// The light map array type parameter of mConfig.
    agl::utl::Parameter<sead::FixedSafeString<32>> mConfigType;  // 0x2d20
    /// The parameter object that stores the LUT parameters.
    agl::utl::ParameterObj mLUTParam;  // 0x2d70
    /// The scale the normal maps are generated with.
    f32 mNormalMapScale = 0.25f;  // 0x2da0
    /// Not modelled yet: the constructor clears this member, which no decompiled code reads.
    u32 _2da4 = 0;  // 0x2da4
    /// The GPU memory the light maps render their per-frame data into.
    GPUMemAddrBase mLightMapMemAddr;  // 0x2da8
    /// The state flags of the manager, see Flag.
    u16 mFlags = 0x2c;  // 0x2dc0
    /// The buffer of the light maps that is current, toggled on every update().
    u8 mCurrentBufferIndex = 0;  // 0x2dc2
    /// The debug texture page of the manager.
    agl::utl::DebugTexturePage mDebugTexturePage;  // 0x2dc8
};
KSYS_CHECK_SIZE_NX150(LightMapMgr, 0x3008);

}  // namespace lght

}  // namespace agl
