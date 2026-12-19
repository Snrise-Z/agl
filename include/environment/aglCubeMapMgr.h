#pragma once

#include <basis/seadTypes.h>
#include <container/seadOffsetList.h>
#include <gfx/seadCamera.h>
#include <gfx/seadProjection.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglTextureData.h"
#include "environment/aglCubeMap.h"
#include "utility/aglParameter.h"

namespace sead {
class Heap;
}  // namespace sead

namespace agl {

class DrawContext;
class RenderBuffer;
class TextureData;

namespace env {

/// The cube map manager owns the cube maps the game uses for environment lighting.
///
/// The real class lives in Nintendo's agl library; only the parts needed by the decompiled code
/// are modelled here. The manager derives from agl::utl::IParameterIO in the original; the base
/// is not modelled yet, so the fields below are placed at their real offsets with padding.
class CubeMapMgr {
public:
    /// How an HDR cube map is encoded when it is written out.
    enum HDREncodeType {
        /// 8-bit unorm, no HDR coefficient.
        cHDREncodeType_Unorm8 = 0,
        /// BC3 with the cube map manager's HDR coefficient.
        cHDREncodeType_BC3 = 1,
        /// BC3 with the HDR coefficient stored in the unit's buffer.
        cHDREncodeType_BC3WithBufferCoeff = 2,
    };

    /// A hook the game installs on the manager: the manager calls it while a cube map face is
    /// rendered. The decompiled library never assigns one, so the interface is taken from its call
    /// sites.
    class Callback {
    public:
        virtual void invoke(agl::DrawContext* draw_context, void* data) = 0;
    };

    class CreateArg;
    class UpdateAgent;
    class CreatorUnit;
    class ReservedUnit;
    class Unit;

    CubeMapMgr();
    ~CubeMapMgr();

    void initialize(const CreateArg& create_arg, sead::Heap* heap);
    void clearIlluminant(bool);

    static void getCubeMapProjection(sead::PerspectiveProjection* projection, f32 near, f32 far);
    static void getCubeMapCamera(sead::DirectCamera* camera, u32 index,
                                 const sead::Vector3f& position);

    /// Returns the name of the reserved unit, which is also what it is looked up by.
    const char* getUnitName(ReservedUnit* unit) const;
    /// Returns the index the reserved unit was assigned by the manager.
    s32 getUnitIndex(ReservedUnit* unit) const;
    /// Returns the index of the reserved unit with the given name, or -1 if there is none.
    s32 searchUnitIndex(const sead::SafeString& name) const;

private:
    u8 _000[0x218];  // 0x000

public:
    /// The reserved units the manager keeps alive and looks up by name.
    sead::OffsetList<ReservedUnit> mReservedUnits;  // 0x218

private:
    u8 _230[0x248 - 0x230];  // 0x230

public:
    /// The unit that converts the rendered cube map and the one the filter reads from.
    CreatorUnit* mCreatorUnit;  // 0x248
    CreatorUnit* mFilterUnit;   // 0x250

private:
    u8 _258[0x29c - 0x258];  // 0x258

public:
    /// Number of mip levels the cube map filter is rendered into.
    u32 mCubeMapMipLevelNum;  // 0x29c

private:
    u8 _2a0[0x2a8 - 0x2a0];  // 0x2a0

public:
    /// The format of the cube map image.
    agl::TextureFormat mCubeMapFormat;  // 0x2a8
    /// The format of the cube map the scene is rendered into.
    agl::TextureFormat mCubeMapRenderFormat;  // 0x2ac
    /// The format of the cube map the filter is rendered into.
    agl::TextureFormat mCubeMapFilterFormat;  // 0x2b0

private:
    u8 _2b4[0x2b8 - 0x2b4];  // 0x2b4

public:
    /// The LOD bias the filter is rendered with; when the flag below is set it is a mip level
    /// count instead.
    f32 mCubeMapFilterLod;  // 0x2b8

private:
    u8 _2bc[0x2c4 - 0x2bc];  // 0x2bc

public:
    /// Whether mCubeMapFilterLod is a mip level index rather than a LOD bias.
    u32 mCubeMapFilterLodIsMip;  // 0x2c4

private:
    u8 _2c8[0x428 - 0x2c8];  // 0x2c8

public:
    /// The unit render mode the update agent is started with.
    s32 mUnitRenderMode;  // 0x428

private:
    u8 _42c[0x430 - 0x42c];  // 0x42c

public:
    /// The exposure coefficient applied to the HDR cube map.
    f32 mHdrCoeff;     // 0x430
    f32 mHdrCoeffMax;  // 0x434

public:
    /// The default position of a reserved unit.
    sead::Vector3f mUnitPosition;  // 0x438

    /// Hooks the game installs; see Callback.
    Callback* mFaceCallback;    // 0x448
    Callback* mFilterCallback;  // 0x450

    union {
        /// Render options; bit 0 renders colour, bits 29/30 select the conversion.
        u32 mRenderFlags;  // 0x458
        struct {
            u16 _458;  // 0x458
            /// Whether the cube maps are stored as cube map arrays.
            u8 mCubeMapArraySupported;  // 0x45a
            /// More render options; bit 6 switches the filter path.
            u8 mRenderFlags2;  // 0x45b
        };
    };

private:
    u8 _45c[0x900 - 0x45c];  // 0x45c
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr, 0x900);

/// One cube map managed by CubeMapMgr: the cube map itself and the buffers used to convert and
/// write it out.
class CubeMapMgr::Unit {
public:
    virtual ~Unit();

    virtual void initialize(sead::Heap* heap, CubeMapMgr* mgr);
    virtual void initialize(sead::Heap* heap, CubeMapMgr* mgr, GPUMemVoidAddr addr, u32 size,
                            GPUMemVoidAddr addr2, u32 size2);
    virtual void initialize(sead::Heap* heap, CubeMapMgr* mgr, CubeMap* cube_map,
                            GPUMemVoidAddr addr, u32 size);
    virtual void reformat(const agl::TextureData& texture_data);
    virtual void reformat(agl::TextureFormat format, u32 width, u32 height);

    /// Writes the cube map to \a file_path as a set of TGA files, and optionally updates the
    /// matching ftxb texture file.
    void outputFile(agl::DrawContext* draw_context, const sead::SafeString& file_path,
                    HDREncodeType encode_type, bool create_ftxb);

    friend class CubeMapMgr;

private:
    /// Initializes the 1x1 texture the HDR coefficient is read back through from mAddrB.
    void initializeConvertTexture_();

    CubeMapMgr* mCubeMapMgr;      // 0x08
    CubeMap* mCubeMap;            // 0x10
    TextureData mConvertTexture;  // 0x18
    /// Whether the unit created the cube map itself and therefore has to destroy it; it also
    /// selects which image reformat() sets the cube map up from.
    bool mCubeMapIsOwned;   // 0x140
    GPUMemAddrBase mAddrA;  // 0x148
    u32 mSizeA;             // 0x160
    GPUMemAddrBase mAddrB;  // 0x168
    u32 mSizeB;             // 0x180
    /// The index the manager assigned to this unit.
    s32 mUnitIndex;  // 0x184
    /// The cube map array slice the output renderer samples.
    s32 mCubeMapArrayIndex;  // 0x188
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr::Unit, 0x190);

/// The unit that converts a rendered cube map into the image the environment lighting samples.
class CubeMapMgr::CreatorUnit : public Unit {
    friend class CubeMapMgr;

public:
    CreatorUnit();
    ~CreatorUnit() override;

    void generateMipMap(agl::DrawContext* draw_context, u32 cube_map_array_index, u32 mip_level);
    void encodeHDR(agl::DrawContext* draw_context, CubeMap* cube_map, u32 cube_map_array_index,
                   ReservedUnit* unit);

private:
    TextureSampler mSampler;         // 0x190
    TextureSampler mFilterSampler;   // 0x300
    TextureSampler mScratchSampler;  // 0x470
};

/// A cube map unit the manager keeps in its list and that can be looked up by name.
class CubeMapMgr::ReservedUnit : public Unit {
    friend class CubeMapMgr;

    // The parameter list and parameter object the unit registers its parameters in; not modelled
    // yet.
    u8 _190[0x1e0 - 0x190];  // 0x190

public:
    /// Textures the game hands to the unit; when set, the manager converts them instead of the
    /// cube map it rendered itself.
    agl::TextureData* mExternalTexture;        // 0x1e0
    agl::TextureData* mExternalOutputTexture;  // 0x1e8
    agl::TextureData* mSaveTexture;            // 0x1f0
    agl::TextureData* mSaveOutputTexture;      // 0x1f8

private:
    u8 _200[0x230 - 0x200];  // 0x200

public:
    /// The name the unit is looked up by.
    agl::utl::Parameter<sead::FixedSafeString<64>> mName;  // 0x230

private:
    u8 _2a0[0x2b8 - 0x2a0];  // 0x2a0

public:
    /// The position the cube map is captured at.
    sead::Vector3f mPosition;  // 0x2b8

private:
    u8 _2c4[0x2e0 - 0x2c4];  // 0x2c4

public:
    /// The near plane of the capture camera.
    f32 mNear;  // 0x2e0

private:
    u8 _2e4[0x300 - 0x2e4];  // 0x2e4

public:
    /// The far plane of the capture camera.
    f32 mFar;  // 0x300

private:
    u8 _304[0x1a00 - 0x304];  // 0x304

public:
    /// How often the blur is repeated.
    u32 mGaussianRepetitionNum;  // 0x1a00

private:
    u8 _1a04[0x1a28 - 0x1a04];  // 0x1a04

public:
    /// How often the cube map is rendered.
    s32 mRenderingRepetitionNum;  // 0x1a28

private:
    u8 _1a2c[0x1a30 - 0x1a2c];  // 0x1a2c

public:
    /// The number of render passes that are still pending.
    s32 mRemainingRepetitionNum;  // 0x1a30

private:
    u8 _1a34[0x1a38 - 0x1a34];  // 0x1a34

public:
    /// How the cube map is encoded when it is written out.
    HDREncodeType mHDREncodeType;  // 0x1a38

private:
    u8 _1a3c[0x1a48 - 0x1a3c];  // 0x1a3c

public:
    /// The name the cube map is written out under.
    sead::BufferedSafeString mFileName;  // 0x1a48

private:
    u8 _1a60[0x1e60 - 0x1a60];  // 0x1a60

public:
    /// Unit flags; bit 1 marks that the cube map's first mip levels still have to be filled.
    u32 mFlags;  // 0x1e60

private:
    u8 _1e64[0x1e98 - 0x1e64];  // 0x1e64
};

/// The worker that renders the reserved units' cube maps face by face.
class CubeMapMgr::UpdateAgent : public sead::hostio::Node {
    friend class CubeMapMgr;

public:
    UpdateAgent();
    ~UpdateAgent();

    /// Stops the agent and removes it from the manager's update queue.
    void terminate();

    /// The render buffer the current face is drawn into.
    agl::RenderBuffer* getRenderBufferPtr() const;

    /// Recomputes the capture camera for the current face.
    void update();

    /// Starts rendering the current face at \a mip_level.
    void begin(agl::DrawContext* draw_context, u32 mip_level);
    /// Finishes the current face and advances to the next one.
    void end(agl::DrawContext* draw_context);
    /// Converts, filters and writes out the cube map once all faces are rendered.
    void backend(agl::DrawContext* draw_context);

private:
    sead::PerspectiveProjection mProjection;  // 0x008
    sead::DirectCamera mCamera;               // 0x0c8
    sead::Viewport mViewport;                 // 0x130
    /// The unit that converts the cube map.
    CreatorUnit* mCreatorUnit;  // 0x158
    /// The unit the filter reads from.
    CreatorUnit* mFilterUnit;  // 0x160
    /// The reserved unit whose cube map is being rendered.
    ReservedUnit* mReservedUnit;  // 0x168
    /// How the cube map is rendered, taken from the manager.
    s32 mRenderMode;  // 0x170
    /// The texture the filter renders into.
    agl::TextureData* mFilterTexture;  // 0x178
    /// The position the capture camera is placed at.
    sead::Vector3f mPosition;  // 0x180
    /// The near plane of the capture camera.
    f32 mNear;  // 0x18c
    /// The far plane of the capture camera.
    f32 mFar;  // 0x190
    /// The cube map face (0..5) that is being rendered.
    u32 mFaceIndex;  // 0x194
    /// The face the capture camera was last set up for; 0xffffffff when none.
    u32 mAppliedFaceIndex;  // 0x198
    /// Set to zero by the constructor; not read by the decompiled code yet.
    s32 _19c;  // 0x19c
    /// Whether end() has to run the conversion once the faces are done.
    bool mHasBackend;  // 0x1a0
    /// Whether the current cube map is finished.
    bool mFinished;           // 0x1a1
    CubeMapMgr* mCubeMapMgr;  // 0x1a8
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr::UpdateAgent, 0x1b0);

}  // namespace env
}  // namespace agl
