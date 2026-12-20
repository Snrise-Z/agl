#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <gfx/seadColor.h>
#include <math/seadVector.h>

#include <nn/gfx/detail/gfx_State-api.nvn.8.h>

#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemAddr.h"
#include "common/aglGPUMemBlock.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureDataImageAccessor.h"
#include "detail/aglUniformBlock.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
class TextureData;
}  // namespace agl

namespace nn::g3d {
class MaterialObj;
class ModelObj;
class ResMaterial;
class ResModel;
class ResVertex;
}  // namespace nn::g3d

namespace agl::utl {

/// Collects the models and materials that have to be drawn into the color and depth buffers used
/// to pick the objects under the cursor. The pick id is encoded in the color target; the same data
/// is written as a GPU buffer for the picking shader.
class PickBuffer {
public:
    struct InitArg {
        s32 mMaxMaterialDrawEntries;  // 0x00
        s32 mMaxShapeDrawEntries;     // 0x04
        u32 mColorWidth;              // 0x08
        u32 mColorHeight;             // 0x0c
        bool mUseIndexColor;          // 0x10
    };

    /// The data the picking shader reads for one material.
    struct MaterialPickData {
        sead::Color4f mColor;    // 0x00
        f32 mTexMtx0[8];         // 0x10
        u32 mAlphaTestEnable;    // 0x30
        f32 mAlphaTestRefValue;  // 0x34
    };

    /// One material that a model draws in the pick pass.
    struct MaterialDrawEntry {
        nn::g3d::ModelObj* mModelObj;              // 0x00
        const nn::g3d::ResModel* mResModel;        // 0x08
        nn::g3d::MaterialObj* mMaterialObj;        // 0x10
        const nn::g3d::ResMaterial* mResMaterial;  // 0x18
        u32 mMaterialIndex;                        // 0x20
        s32 mTextureIndex;                         // 0x24
        u32 mShapeDrawEntryIndex;                  // 0x28
        s32 mTexMtx0ParamIndex;                    // 0x2c
        UniformBlock mUniformBlock;                // 0x30
    };

    /// One shape that is drawn with a material, together with its vertex state.
    struct ShapeDrawEntry {
        nn::gfx::detail::VertexStateImpl<nn::gfx::DefaultApi> mVertexState;  // 0x000
        u8 _20[0x108];                                                       // 0x020
        UniformBlock* mUniformBlock;                                         // 0x128
        u16 mUniformBlockOffset;                                             // 0x130
        u8 _132[6];                                                          // 0x132
    };

    bool initPickBufferResources(sead::Heap* heap, const InitArg& arg);
    void allocPickColorTexture(agl::DrawContext* draw_context);
    bool addModelDrawEntries(nn::g3d::ModelObj* model_obj, u64 color,
                             agl::UniformBlock* uniform_block, u32 offset);
    void addMaterialDrawEntry(nn::g3d::ModelObj* model_obj, const nn::g3d::ResModel* res_model,
                              nn::g3d::MaterialObj* material_obj,
                              const nn::g3d::ResMaterial* res_material, u32 material_index,
                              u64 color, agl::UniformBlock* uniform_block, u32 offset);
    bool tryAddMaterialDrawEntry(const nn::g3d::ResModel* res_model,
                                 const nn::g3d::ResMaterial* res_material, u32 material_index,
                                 u64 color, agl::UniformBlock* uniform_block, u32 offset);

    // Not yet implemented: the original function at 0x13befd0. Prepares the readback image buffer
    // of the color texture with the given heap and draws the color target into it; returns whether
    // the heap can hold the image buffer.
    bool beginPeek(sead::Heap* heap);
    // Not yet implemented: the original function at 0x13bf0ac. Reads the pick id of the pixel at
    // the normalised position @a uv into @a pick_id, packed as four 16-bit channels with the first
    // channel in the highest bits; returns whether the pixel is not empty.
    bool peek(u64* pick_id, const sead::Vector2f& uv) const;
    // Not yet implemented: the original function at 0x13bf1c8. Releases the image buffer that
    // beginPeek allocated.
    void finalizePeek();

private:
    // Not yet implemented: this is the original function at 0x13bd910. Its first (object)
    // argument is unread there, so modelling it as a member function is an assumption about the
    // original signature.
    void setupShapeDrawEntry(ShapeDrawEntry* shape_entry, void* vertex_state_memory,
                             const nn::g3d::ResVertex* res_vertex);

    s32 mMaxMaterialDrawEntries = 0;                       // 0x000
    s32 mMaxShapeDrawEntries = 0;                          // 0x004
    u32 mColorWidth = 0;                                   // 0x008
    u32 mColorHeight = 0;                                  // 0x00c
    agl::RenderBuffer mRenderBuffer;                       // 0x010
    agl::RenderTargetColor mColorTarget;                   // 0x078
    agl::RenderTargetDepth mDepthTarget;                   // 0x1f0
    agl::TextureDataImageAccessor mColorImageAccessor;     // 0x368
    sead::Buffer<MaterialDrawEntry> mMaterialDrawEntries;  // 0x6e8
    agl::GPUMemBlock<u8> mColorMemBlock;                   // 0x6f8
    u32 mColorMemBlockSize = 0;                            // 0x730
    u32 mColorEntryStride = 0;                             // 0x734
    sead::Buffer<ShapeDrawEntry> mShapeDrawEntries;        // 0x738
    u8* mVertexStateMemory = nullptr;                      // 0x748
    u32 mVertexStateMemorySize = 0;                        // 0x750
    u32 mVertexStateMemoryStride = 0;                      // 0x754
    u32 mNumMaterialDrawEntries = 0;                       // 0x758
    u32 mNumShapeDrawEntries = 0;                          // 0x75c
    agl::TextureData* mColorTexture = nullptr;             // 0x760
    agl::TextureData* mDepthTexture = nullptr;             // 0x768
    agl::GPUMemAddrBase mDepthHiZAddr;                     // 0x770
    agl::UniformBlock mUniformBlock;                       // 0x788
    agl::GPUMemBlock<sead::Vector4f> mUniformMemBlock;     // 0x800
    u8 _838[0x38];                                         // 0x838
    bool mUseIndexColor = true;                            // 0x870
    bool mInitialized = false;                             // 0x871
    u8 _872[6];                                            // 0x872
};

KSYS_CHECK_SIZE_NX150(PickBuffer::InitArg, 0x14);
KSYS_CHECK_SIZE_NX150(PickBuffer::MaterialPickData, 0x38);
KSYS_CHECK_SIZE_NX150(PickBuffer::MaterialDrawEntry, 0xa8);
KSYS_CHECK_SIZE_NX150(PickBuffer::ShapeDrawEntry, 0x138);
KSYS_CHECK_SIZE_NX150(PickBuffer, 0x878);

}  // namespace agl::utl
