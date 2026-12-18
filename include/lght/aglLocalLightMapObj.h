#pragma once

#include <cfloat>
#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>
#include <prim/seadSafeString.h>

#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "detail/aglUniformBlock.h"
#include "lght/aglSH.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::lght {

class LightMapMgr;

/// The texture format the local light maps are allocated with. The texture holds the light map in
/// its image and the spherical harmonics data in its mip levels.
extern TextureFormat localLightMapFormat;

/// A local light map object. It holds the light map texture of a dynamic environment and uploads
/// its per-view uniform data to the GPU.
class LocalLightMapObj : public sead::hostio::Node {
public:
    class CreateArg {
    public:
        CreateArg();
        virtual ~CreateArg() = default;

        u32 mLightMapSize;  // 0x08
        u8 mMipLevelNum;    // 0x0c
    };
    KSYS_CHECK_SIZE_NX150(CreateArg, 0x10);

    /// One entry of the light map table: the light map the model is assigned to, its mip level and
    /// the intensity the entry is rendered with. A negative light map index marks an unused entry.
    class LightMapInfo {
    public:
        s8 mLightMapIndex = -1;  // 0x0
        s8 mMipLevel = 0;        // 0x1
        f32 mIntensity = 0.0f;   // 0x4

        ~LightMapInfo() {}
    };
    KSYS_CHECK_SIZE_NX150(LightMapInfo, 0x8);

    /// A render buffer together with the six render targets of its cube map faces.
    class RenderBufferSet {
    public:
        RenderBuffer mRenderBuffer;               // 0x000
        RenderTargetColor mRenderTargetColor[6];  // 0x068
    };
    KSYS_CHECK_SIZE_NX150(RenderBufferSet, 0x938);

    LocalLightMapObj();
    virtual ~LocalLightMapObj();

    void destroyBuffer();
    void initialize(const CreateArg& arg, sead::Heap* heap);
    void initializeTexture_(u32 size, s32 cube_map, sead::Heap* heap);

    bool setLightMapInfo(s32 index, s32 light_map_index, s32 mip_level, f32 intensity);
    bool setSHInfo(s32 index, s32 value, f32 intensity);
    bool setSHFloatArray(s32 index, const f32* values, u32 num);
    void setBufferIndex(s32 buffer_index);

    /// The light map texture sampler; model draw code activates it to read the assigned light map.
    const TextureSampler& getTextureSampler() const { return mTextureSampler; }

    /// The world position of the object; the light probe data is looked up here.
    const sead::Vector3f& getPosition() const { return mPosition; }
    /// Assigns the SH colour the spherical harmonics are scaled with when they are uploaded.
    void setSHColor(const sead::Color4f& color) { mSHColor = color; }

    void updateGPU() const;
    static void applyGraphicsContext(agl::DrawContext* draw_context);
    void draw(agl::DrawContext* draw_context, const LightMapMgr& light_map_mgr,
              s32 view_index) const;
    bool updateSHDataId(s32 id);

private:
    sead::FixedSafeString<128> mName;                                      // 0x008
    bool mIsValid = true;                                                  // 0x0a0
    u32 mFlags = 0;                                                        // 0x0a4
    sead::Vector3f mPosition = sead::Vector3f(FLT_MAX, FLT_MAX, FLT_MAX);  // 0x0a8
    sead::Buffer<LightMapInfo> mLightMapInfo;                              // 0x0b8
    s32 mSHDataId = -1;                                                    // 0x0c8
    u8 mMipLevelNum = 0;                                                   // 0x0cc
    s8 mSHInfoIndex = -1;                                                  // 0x0cd
    f32 mSHInfoValue = 0.0f;                                               // 0x0d0
    sead::Color4f mSHColor = sead::Color4f::cWhite;                        // 0x0d4
    SH mSH;                                                                // 0x0e4
    // draw is const but binds the render buffer of the set and retargets its render targets to the
    // mip level that is rendered.
    mutable sead::Buffer<RenderBufferSet> mRenderBuffer;  // 0x150
    TextureSampler mTextureSampler;                       // 0x160
    TextureData mTextureData;                             // 0x2d0
    GPUMemAddrBase mLightMapMemAddr;                      // 0x3f8
    GPUMemAddrBase mSHMemAddr;                            // 0x410
    UniformBlock mBlock0;                                 // 0x428
    UniformBlock mBlock1;                                 // 0x4a0
};
KSYS_CHECK_SIZE_NX150(LocalLightMapObj, 0x518);

}  // namespace agl::lght
