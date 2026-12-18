#pragma once

#include <basis/seadTypes.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglTextureData.h"
#include "environment/aglCubeMap.h"

namespace sead {
class DirectCamera;
class Heap;
class PerspectiveProjection;
}  // namespace sead

namespace agl {

class DrawContext;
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

    class CreateArg;
    class UpdateAgent;
    class CreatorUnit;
    class ReservedUnit;
    class Unit;

    CubeMapMgr();
    ~CubeMapMgr();

    void initialize(const CreateArg& create_arg, sead::Heap* heap);
    void clearIlluminant(bool);

    void getCubeMapProjection(sead::PerspectiveProjection* projection, f32 near, f32 far);
    void getCubeMapCamera(sead::DirectCamera* camera, u32 index, const sead::Vector3f& position);

private:
    u8 _000[0x430];  // 0x000

public:
    /// The exposure coefficient applied to the HDR cube map.
    f32 mHdrCoeff;     // 0x430
    f32 mHdrCoeffMax;  // 0x434

private:
    u8 _438[0x458 - 0x438];  // 0x438
    u8 _458[0x45a - 0x458];  // 0x458

public:
    /// Whether the cube maps are stored as cube map arrays.
    u8 mCubeMapArraySupported;  // 0x45a
};

/// One cube map managed by CubeMapMgr: the cube map itself and the buffers used to convert and
/// write it out.
class CubeMapMgr::Unit {
public:
    virtual ~Unit();

    void initialize(sead::Heap* heap, CubeMapMgr* mgr);
    void initialize(sead::Heap* heap, CubeMapMgr* mgr, GPUMemVoidAddr addr, u32 size,
                    GPUMemVoidAddr addr2, u32 size2);
    void initialize(sead::Heap* heap, CubeMapMgr* mgr, CubeMap* cube_map, GPUMemVoidAddr addr,
                    u32 size);
    void reformat(const agl::TextureData& texture_data);
    void reformat(agl::TextureFormat format, u32 width, u32 height);

    /// Writes the cube map to \a file_path as a set of TGA files, and optionally updates the
    /// matching ftxb texture file.
    void outputFile(agl::DrawContext* draw_context, const sead::SafeString& file_path,
                    HDREncodeType encode_type, bool create_ftxb);

private:
    CubeMapMgr* mCubeMapMgr;      // 0x08
    CubeMap* mCubeMap;            // 0x10
    TextureData mConvertTexture;  // 0x18
    u8 _140;                      // 0x140
    GPUMemAddrBase mAddrA;        // 0x148
    u32 mSizeA;                   // 0x160
    GPUMemAddrBase mAddrB;        // 0x168
    u32 mSizeB;                   // 0x180
    s32 _184;                     // 0x184
    /// The cube map array slice the output renderer samples.
    s32 mCubeMapArrayIndex;  // 0x188
};

}  // namespace env
}  // namespace agl
