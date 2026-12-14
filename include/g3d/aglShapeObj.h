#pragma once

#include <nn/gfx/detail/gfx_Buffer-api.nvn.8.h>
#include <nn/gfx/gfx_Common.h>
#include <basis/seadTypes.h>

namespace nn::g3d {

/// The shape object of an nn::g3d model. The SDK does not provide the class definition yet, so the
/// layout is reconstructed from the SDK functions that use it.
class ShapeObj {
public:
    u8 _00[8];                                                             // 0x00
    u32 mFlags;                                                            // 0x08
    u8 _0c;                                                                // 0x0c
    bool mSplitBlockBuffer;                                                // 0x0d
    u8 mNumShape;                                                          // 0x0e
    u8 mNumSubMesh;                                                        // 0x0f
    u8 _10[0x10];                                                          // 0x10
    nn::gfx::detail::BufferImpl<nn::gfx::ApiVariationNvn8>* mBlockBuffer;  // 0x20
};

}  // namespace nn::g3d

namespace agl::g3d {

/// Helpers for nn::g3d::ShapeObj.
class ShapeObj {
public:
    static void* Map(nn::g3d::ShapeObj* shape_obj, s32 shape_index, s32 sub_mesh_index);
    static void FlushAndUnmap(nn::g3d::ShapeObj* shape_obj, s32 shape_index, s32 sub_mesh_index);
};

}  // namespace agl::g3d
