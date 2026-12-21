#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <container/seadListImpl.h>
#include <container/seadOffsetList.h>
#include <container/seadSafeArray.h>
#include <gfx/seadCamera.h>
#include <gfx/seadColor.h>
#include <gfx/seadProjection.h>
#include <gfx/seadViewport.h>
#include <hostio/seadHostIONode.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>
#include <thread/seadCriticalSection.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglTextureData.h"
#include "environment/aglCubeMap.h"
#include "pfx/aglpfxColorCorrection.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterList.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}  // namespace sead

namespace agl {

class DrawContext;
class RenderBuffer;
class ShaderProgram;
class TextureData;

namespace env {

/// The cube map manager owns the cube maps the game uses for environment lighting.
///
/// The cube map image is a single GPU buffer that holds one cube map per reserved unit; whether it
/// is a cube map array image depends on whether the device supports cube map arrays. The units
/// themselves are parameters of the manager's parameter object, so the manager knows which of them
/// are enabled after its parameters have been read.
class CubeMapMgr : public sead::hostio::Node, public agl::utl::IParameterIO {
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

    /// An illuminant the manager keeps the rendering state of, looked up by name.
    struct IlluminantEntity {
        sead::SafeString mName;           // 0x00
        const sead::Vector3f* mPosition;  // 0x10
    };

    /// An illuminant texture the manager keeps the rendering state of, looked up by name.
    struct IlluminantTexture {
        sead::SafeString mName;          // 0x00
        const TextureSampler* mTexture;  // 0x10
    };

    CubeMapMgr();
    ~CubeMapMgr() override;

    void initialize(const CreateArg& create_arg, sead::Heap* heap);
    void clearIlluminant(bool);

    static void getCubeMapProjection(sead::PerspectiveProjection* projection, f32 near, f32 far);
    static void getCubeMapCamera(sead::DirectCamera* camera, u32 index,
                                 const sead::Vector3f& position);

    /// Returns the cube map of the reserved unit.
    CubeMap* getCubeMap(ReservedUnit* unit) const;
    /// Returns the name of the reserved unit, which is also what it is looked up by.
    const char* getUnitName(ReservedUnit* unit) const;
    /// Returns the index the reserved unit was assigned by the manager.
    s32 getUnitIndex(ReservedUnit* unit) const;
    /// Returns the index of the reserved unit with the given name, or -1 if there is none.
    s32 searchUnitIndex(const sead::SafeString& name) const;

    /// Sets the position the cube map of the reserved unit is captured at.
    void setUnitPosition(ReservedUnit* unit, const sead::Vector3f& position);
    const sead::Vector3f& getUnitPosition(const ReservedUnit* unit) const;
    f32 getUnitNear(const ReservedUnit* unit) const;
    f32 getUnitFar(const ReservedUnit* unit) const;
    /// Sets whether the reserved unit's cube map is cleared before it is rendered into.
    void setUnitBufferClear(ReservedUnit* unit, bool clear);
    /// Returns whether the cube map of the reserved unit has been rendered and is not written out.
    bool isUnitRenderingFinished(const ReservedUnit* unit) const;

    /// Queues every reserved unit that is not already queued for rendering.
    void pushUpdateRequestAll();
    /// Drops every pending update request.
    void eraseUpdateRequestAll();
    /// Takes the first pending update request and hands it to the update agent. The face the agent
    /// is set to render is \a face_index unless it is -1, in which case it keeps its face.
    void popUpdateRequest(UpdateAgent* agent, bool, u32 face_index);

    /// Re-reads the illuminant information of every reserved unit.
    void rebindIlluminant();
    void addIlluminantEntity(const sead::SafeString& name, const sead::Vector3f* position);
    void addIlluminantTexture(const sead::SafeString& name, const TextureSampler* texture);

    /// Draws the cube map of the reserved unit as an illuminant of the scene.
    void drawIlluminant(agl::DrawContext* draw_context, const ReservedUnit* unit,
                        const sead::Projection* projection, const sead::Camera* camera) const;
    /// Draws the debug spheres and illuminants of the reserved units.
    void drawDebug(agl::DrawContext* draw_context, const agl::RenderBuffer* render_buffer,
                   const sead::Projection* projection, const sead::Camera* camera,
                   bool draw_name) const;

protected:
    /// Re-registers the parameter lists of the reserved units that the parameters enabled.
    void postRead_() override;

private:
    /// Queues the unit for rendering. Returns false if it is already queued.
    bool pushUpdateRequest(ReservedUnit* unit);

    /// Returns the illuminant entity the game registered under \a name, or nullptr if there is
    /// none (including when \a name is empty).
    const IlluminantEntity* findIlluminantEntity(const sead::SafeString& name) const;
    /// Returns the illuminant texture the game registered under \a name, or nullptr if there is
    /// none (including when \a name is empty).
    const IlluminantTexture* findIlluminantTexture(const sead::SafeString& name) const;

    /// Releases the reserved unit: it is removed from the manager's lists so that it is picked up
    /// by the next render.
    void free(ReservedUnit* unit);

    /// Rebuilds the cube map image and the unit indices from the reserved units.
    void updateValidateInfo(bool validate);

private:
    /// The parameter object the reserved unit parameter lists are registered in.
    agl::utl::ParameterObj mParamObj;  // 0x1d8

public:
    /// The storage of the reserved units.
    sead::Buffer<ReservedUnit> mReservedUnitBuffer;  // 0x208
    /// The units the parameters enabled; they are looked up by name.
    sead::OffsetList<ReservedUnit> mReservedUnits;  // 0x218

private:
    /// The units that are waiting to be rendered.
    sead::OffsetList<ReservedUnit> mUpdateRequestList;  // 0x230

public:
    /// The unit that converts the rendered cube map and the one the filter reads from.
    CreatorUnit* mCreatorUnit;  // 0x248
    CreatorUnit* mFilterUnit;   // 0x250

private:
    /// The GPU memory the cube map image of every reserved unit is allocated in.
    GPUMemAddrBase mCubeMapAddr;  // 0x258
    /// The size of the cube map image of mCubeMapNum cube maps.
    u32 mCubeMapAddrSize;  // 0x270
    /// The size of the image of one cube map, including its mip levels.
    u32 mCubeMapImageSize;  // 0x274
    /// The GPU memory the mip levels of the cube map image are allocated in.
    GPUMemAddrBase mCubeMapMipAddr;  // 0x278
    u32 mCubeMapMipAddrSize;         // 0x290
    u32 mCubeMapMipImageSize;        // 0x294

public:
    /// The width and height of one cube map face.
    u32 mCubeMapSize;  // 0x298
    /// Number of mip levels the cube map filter is rendered into; see UpdateAgent::backend.
    u32 mCubeMapMipLevelNum;  // 0x29c
    /// Number of cube maps the manager owns, one per reserved unit.
    u32 mCubeMapNum;  // 0x2a0
    /// Number of reserved units that are enabled.
    u32 mReservedUnitNum;  // 0x2a4
    /// The format of the cube map image.
    agl::TextureFormat mCubeMapFormat;  // 0x2a8
    /// The format of the cube map the scene is rendered into.
    agl::TextureFormat mCubeMapRenderFormat;  // 0x2ac
    /// The format of the cube map the filter is rendered into.
    agl::TextureFormat mCubeMapFilterFormat;  // 0x2b0
    /// Number of mip levels of the cube map image.
    u32 mCubeMapImageMipLevelNum;  // 0x2b4

    /// The LOD bias the filter is rendered with; when the flag below is set it is a mip level
    /// count instead.
    f32 mCubeMapFilterLod;  // 0x2b8

    /// The factor a mip level is scaled with before the blur iteration count of the level is
    /// calculated; see mCubeMapFilterMipPower and generateMipMap().
    f32 mCubeMapFilterMipScale;  // 0x2bc
    /// The exponent the scaled mip level of mCubeMapFilterMipScale is raised to.
    f32 mCubeMapFilterMipPower;  // 0x2c0

public:
    /// Whether mCubeMapFilterLod is a mip level index rather than a LOD bias.
    u32 mCubeMapFilterLodIsMip;  // 0x2c4

private:
    u8 _2c8[0x2d0 - 0x2c8];  // 0x2c8

public:
    /// The illuminants the game registered since the manager was cleared.
    sead::Buffer<IlluminantEntity> mIlluminantEntities;   // 0x2d0
    u32 mIlluminantEntityNum;                             // 0x2e0
    sead::Buffer<IlluminantTexture> mIlluminantTextures;  // 0x2e8
    u32 mIlluminantTextureNum;                            // 0x2f8
    /// The cube map image of every reserved unit as a single cube map array; only allocated when
    /// cube map arrays are supported.
    CubeMap* mCubeMapArray;  // 0x300

private:
    u8 _308[0x420 - 0x308];  // 0x308
    u8 _420[0x428 - 0x420];  // 0x420

public:
    /// The unit render mode the update agent is started with.
    s32 mUnitRenderMode;  // 0x428

private:
    /// How a cube map is encoded when it is rendered; copied into the reserved unit.
    HDREncodeType mHDREncodeType;  // 0x42c

public:
    /// The dynamic range the HDR cube map is encoded with.
    f32 mHdrCoeff;  // 0x430
    /// The power the HDR cube map is decoded with.
    f32 mHdrCoeffMax;  // 0x434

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
            bool mCubeMapArraySupported : 1;  // 0x45a
            /// More render options; bit 6 switches the filter path.
            u8 mRenderFlags2;  // 0x45b
        };
    };

    /// The vertex attribute the debug sphere of a reserved unit is drawn with.
    agl::VertexAttribute mDebugAttribute;  // 0x460

private:
    u8 _640[0x880 - 0x640];  // 0x640

    /// Guards mUpdateRequestList.
    sead::CriticalSection mUpdateRequestMutex;  // 0x880
    /// Guards mReservedUnits.
    sead::CriticalSection mReservedUnitsMutex;  // 0x8c0
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr, 0x900);

/// One cube map managed by CubeMapMgr: the cube map itself and the buffers used to convert and
/// write it out.
///
/// The virtual functions modelled here are the ones the cube map manager dispatches through the
/// unit's vtable: the destructor, the three initialize overloads and the two reformat overloads
/// (slots 0x00 to 0x30). The vtable of the derived units has more entries after them that are
/// never dispatched through a vtable slot by the decompiled cube map code.
class CubeMapMgr::Unit {
public:
    virtual ~Unit();

    virtual void initialize(sead::Heap* heap, CubeMapMgr* mgr);
    virtual void initialize(sead::Heap* heap, CubeMapMgr* mgr, GPUMemVoidAddr addr, u32 size,
                            GPUMemVoidAddr addr2, u32 size2);
    virtual void initialize(sead::Heap* heap, CubeMapMgr* mgr, CubeMap* cube_map,
                            GPUMemVoidAddr addr, u32 size);
    virtual void reformat(const agl::TextureData& texture_data);
    virtual void reformat(agl::TextureFormat format, u32 size, u32 mip_level_num);

    /// Writes the cube map to \a file_path as a set of TGA files, and optionally updates the
    /// matching ftxb texture file.
    void outputFile(agl::DrawContext* draw_context, const sead::SafeString& file_path,
                    HDREncodeType encode_type, bool create_ftxb);

    friend class CubeMapMgr;

private:
    /// Initializes the 1x1 texture the HDR coefficient is read back through from mAddrB.
    void initializeConvertTexture_();

    CubeMapMgr* mCubeMapMgr = nullptr;  // 0x08
    CubeMap* mCubeMap = nullptr;        // 0x10
    TextureData mConvertTexture;        // 0x18
    /// Whether the unit created the cube map itself and therefore has to destroy it; it also
    /// selects which image reformat() sets the cube map up from.
    bool mCubeMapIsOwned = false;  // 0x140
    GPUMemAddrBase mAddrA;         // 0x148
    u32 mSizeA = 0;                // 0x160
    GPUMemAddrBase mAddrB;         // 0x168
    u32 mSizeB = 0;                // 0x180
    /// The index the manager assigned to this unit.
    s32 mUnitIndex = -1;  // 0x184
    /// The cube map array slice the output renderer samples.
    s32 mCubeMapArrayIndex = -1;  // 0x188
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr::Unit, 0x190);

/// The unit that converts a rendered cube map into the image the environment lighting samples.
class CubeMapMgr::CreatorUnit : public Unit {
    friend class CubeMapMgr;

public:
    CreatorUnit();
    ~CreatorUnit() override;

    /// Generates the mip levels [mip_level, mip_level_num) of a cube map array slice from the mip
    /// level above each of them.
    void generateMipMap(agl::DrawContext* draw_context, u32 cube_map_array_index, u32 mip_level,
                        u32 mip_level_num);
    /// Converts the cube map of the unit the filter reads from into \a cube_map, encoding the HDR
    /// dynamic range of \a unit when its encode type is not the 8-bit unorm one.
    void encodeHDR(agl::DrawContext* draw_context, CubeMap* cube_map, u32 cube_map_array_index,
                   ReservedUnit* unit);
    /// Draws the six faces of mip level \a mip_level of \a src into the six array slices of \a
    /// dst. \a cube_map_array and \a decode select the variation of the extract program.
    void extractHeadElement(agl::DrawContext* draw_context, agl::TextureData* dst,
                            const TextureSampler& src, u32 mip_level, bool cube_map_array,
                            bool decode);
    /// Convolves what extractHeadElement() drew into \a dst, shrinking it by a factor of four per
    /// pass until a single texel is left. \a cube_map_array selects the variation of the
    /// convolution programs.
    void convolveHeadElement(agl::DrawContext* draw_context, agl::TextureData* dst,
                             const TextureSampler& src, bool cube_map_array);

private:
    TextureSampler mSampler;         // 0x190
    TextureSampler mFilterSampler;   // 0x300
    TextureSampler mScratchSampler;  // 0x470
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr::CreatorUnit, 0x5e0);

/// A cube map unit the manager keeps in its list and that can be looked up by name. The game
/// reserves a unit for every environment light ("illuminant") it sets up and lets the unit render
/// the cube map the environment lighting is taken from.
class CubeMapMgr::ReservedUnit : public Unit,
                                 public agl::utl::IParameterList,
                                 public sead::hostio::Node {
    friend class CubeMapMgr;

public:
    /// The state of one illuminant of the unit. The illuminant refers to an entity of the scene
    /// and to a texture by name; the two names are looked up in the manager's lists.
    struct IlluminantInfo {
        /// Whether the illuminant is drawn.
        bool mEnable;  // 0x00
        /// The name of the entity the illuminant refers to.
        sead::SafeString mReferEntity;  // 0x08
        /// The entity the name was resolved to, or nullptr.
        const IlluminantEntity* mEntity;  // 0x18
        /// The name of the texture the illuminant refers to.
        sead::SafeString mReferTex;  // 0x20
        /// The texture the name was resolved to, or nullptr.
        const IlluminantTexture* mTexture;  // 0x30
        /// The intensity of the illuminant.
        f32 mIntensity;  // 0x38
        /// The scale of the illuminant.
        f32 mScale;  // 0x3c
        /// The colour of the illuminant.
        sead::Color4f mColor;  // 0x40
        /// The factor the colour of the entity the illuminant refers to is multiplied with.
        f32 mDistance;  // 0x50
        /// How the illuminant is blended: 0 adds it to the image, 1 blends it over the image.
        /// The original keeps this 32-bit parameter in a 64-bit slot.
        s64 mBlendType;  // 0x58
    };
    KSYS_CHECK_SIZE_NX150(IlluminantInfo, 0x60);

    /// The parameter object the illuminants of the unit are saved to. preWrite_() fills the
    /// manager's copy from the illuminant info of the unit and postRead_() applies it back.
    class IlluminantSave : public agl::utl::IParameterObj {
    public:
        agl::utl::Parameter<bool> mEnable;                            // 0x30
        agl::utl::Parameter<sead::FixedSafeString<32>> mReferEntity;  // 0x50
        agl::utl::Parameter<sead::FixedSafeString<32>> mReferTex;     // 0xa0
        agl::utl::Parameter<f32> mIntensity;                          // 0xf0
        agl::utl::Parameter<f32> mScale;                              // 0x110
        agl::utl::Parameter<sead::Color4f> mColor;                    // 0x130
        agl::utl::Parameter<f32> mDistance;                           // 0x158
        agl::utl::Parameter<s32> mBlendType;                          // 0x178
    };
    KSYS_CHECK_SIZE_NX150(IlluminantSave, 0x198);

    /// The bits of mFlags.
    enum Flag : u32 {
        /// A render pass of the unit is requested.
        cFlagRenderRequested = 1 << 0,
        /// The cube map is cleared before it is rendered into.
        cFlagBufferClear = 1 << 1,
        /// The position of the manager is applied to the unit.
        cFlagUseManagerPosition = 1 << 2,
        /// The unit stays in the update queue after a render pass.
        cFlagKeepInUpdateQueue = 1 << 3,
        /// The illuminants of the unit are drawn.
        cFlagDrawIlluminant = 1 << 5,
        /// The sphere that shows the cube map is drawn.
        cFlagDrawDebugSphere = 1 << 6,
        /// The debug cube map samples the cube map with the reflection selection.
        cFlagDebugUseReflection = 1 << 7,
        /// The debug cube map samples the mip level mDebugMipLevel.
        cFlagDebugUseMipLevel = 1 << 8,
        /// The debug cube map is drawn without alpha.
        cFlagDebugAlphaAdd = 1 << 9,
    };

    ReservedUnit();
    ~ReservedUnit() override;

    void initialize(sead::Heap* heap, CubeMapMgr* mgr) override;
    void initialize(sead::Heap* heap, CubeMapMgr* mgr, GPUMemVoidAddr addr, u32 size,
                    GPUMemVoidAddr addr2, u32 size2) override;
    void initialize(sead::Heap* heap, CubeMapMgr* mgr, CubeMap* cube_map, GPUMemVoidAddr addr,
                    u32 size) override;

    /// Draws the sphere that shows where the cube map was captured. Returns whether it was drawn;
    /// the sphere blinks, so it is skipped on every other block of ten frames.
    bool drawDebugSphere(agl::DrawContext* draw_context);
    /// Draws the cube map as an illuminant, scaled by \a scale. \a index is the illuminant
    /// texture the cube map is drawn with, or -1 if it has none.
    void drawIlluminant(agl::DrawContext* draw_context, const sead::Matrix44f& projection_matrix,
                        const sead::Matrix34f& view_matrix, f32 scale, u32* index) const;
    /// Resolves the entities and textures the illuminants of the unit refer to in the lists of
    /// the manager. Illuminants without a name or with an unknown name are left unbound.
    void rebindIlluminantInfo();

protected:
    bool preWrite_() const override;
    void postWrite_() const override;
    bool preRead_() override;
    void postRead_() override;

private:
    /// Restores the default state of every illuminant of the unit.
    void clearIlluminantInfo_() {
        for (s32 i = 0; i < 8; i++) {
            IlluminantInfo& info = mIlluminantInfo[i];
            info.mEnable = false;
            info.mReferEntity = sead::SafeString::cEmptyString;
            info.mEntity = nullptr;
            info.mReferTex = sead::SafeString::cEmptyString;
            info.mTexture = nullptr;
            info.mIntensity = 1.0f;
            info.mScale = 1.0f;
            info.mColor = sead::Color4f::cWhite;
            info.mDistance = 3000.0f;
            info.mBlendType = 0;
        }
    }

    /// The node this unit is linked into CubeMapMgr::mReservedUnits with.
    sead::ListNode mReservedNode;  // 0x1e0
    /// The node this unit is linked into CubeMapMgr::mUpdateRequestList with.
    sead::ListNode mUpdateRequestNode;  // 0x1f0

    /// The parameter object of the unit: the manager registers it as "cubemap_unit_%d".
    agl::utl::ParameterObj mParamObj;  // 0x200

public:
    /// The name the unit is looked up by.
    agl::utl::Parameter<sead::FixedSafeString<64>> mName;  // 0x230
    /// The position the cube map is captured at.
    agl::utl::Parameter<sead::Vector3f> mPosition;  // 0x2a0
    /// The near plane of the capture camera.
    agl::utl::Parameter<f32> mNear;  // 0x2c8
    /// The far plane of the capture camera.
    agl::utl::Parameter<f32> mFar;  // 0x2e8
    /// The distance the illuminant is drawn at.
    agl::utl::Parameter<f32> mIlluminantDist;  // 0x308

private:
    /// The colour correction applied to the cube map.
    agl::pfx::ColorCorrection mColorCorrection;  // 0x328

public:
    /// How often the blur is repeated.
    agl::utl::Parameter<s32> mGaussianRepetitionNum;  // 0x19e8

private:
    /// The mip level the debug cube map samples.
    s32 mDebugMipLevel;  // 0x1a08
    /// The scale of the debug unit sphere.
    f32 mDebugSphereScale;  // 0x1a0c

public:
    /// How often the cube map is rendered.
    agl::utl::Parameter<s32> mRenderingRepetitionNum;  // 0x1a10

    /// The number of render passes that are still pending.
    u32 mRemainingRepetitionNum;  // 0x1a30

private:
    /// Counts the frames of the blink of the debug sphere down.
    u32 mDebugBlinkFrame;  // 0x1a34

public:
    /// How the cube map is encoded when it is written out.
    HDREncodeType mHDREncodeType;  // 0x1a38
    /// The HDR dynamic range and decode power the cube map was rendered with.
    f32 mHdrCoeff;     // 0x1a3c
    f32 mHdrCoeffMax;  // 0x1a40
    /// The name the cube map is written out under.
    sead::FixedSafeString<260> mFileName;  // 0x1a48

private:
    /// The illuminants of the unit.
    sead::SafeArray<IlluminantInfo, 8> mIlluminantInfo;  // 0x1b60

public:
    /// Unit flags; see Flag.
    u32 mFlags;  // 0x1e60
    /// Whether the unit is in CubeMapMgr::mReservedUnits.
    agl::utl::Parameter<bool> mEnable;  // 0x1e68

private:
    /// The parameter objects the illuminants of the unit are saved to; filled in by preWrite_().
    sead::Buffer<IlluminantSave> mIlluminantSave;  // 0x1e88
};

KSYS_CHECK_SIZE_NX150(CubeMapMgr::ReservedUnit, 0x1e98);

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

inline bool CubeMapMgr::pushUpdateRequest(ReservedUnit* unit) {
    if (unit->mUpdateRequestNode.isLinked())
        return false;

    mUpdateRequestMutex.lock();
    mUpdateRequestList.pushBack(unit);
    mUpdateRequestMutex.unlock();
    return true;
}

inline const CubeMapMgr::IlluminantEntity*
CubeMapMgr::findIlluminantEntity(const sead::SafeString& name) const {
    if (name.isEmpty())
        return nullptr;

    for (u32 i = 0; i < mIlluminantEntityNum; i++) {
        if (mIlluminantEntities[i].mName == name)
            return &mIlluminantEntities[i];
    }
    return nullptr;
}

inline const CubeMapMgr::IlluminantTexture*
CubeMapMgr::findIlluminantTexture(const sead::SafeString& name) const {
    if (name.isEmpty())
        return nullptr;

    for (u32 i = 0; i < mIlluminantTextureNum; i++) {
        if (mIlluminantTextures[i].mName == name)
            return &mIlluminantTextures[i];
    }
    return nullptr;
}

}  // namespace env
}  // namespace agl
