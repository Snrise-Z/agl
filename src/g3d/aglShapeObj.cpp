#include "g3d/aglShapeObj.h"

namespace agl::g3d {

namespace {

nn::gfx::detail::BufferImpl<nn::gfx::ApiVariationNvn8>*
getBlockBuffer(nn::g3d::ShapeObj* shape_obj, s32 shape_index, s32 sub_mesh_index) {
    nn::gfx::detail::BufferImpl<nn::gfx::ApiVariationNvn8>* buffer = nullptr;
    if (shape_obj->mFlags & 1) {
        buffer = shape_obj->mBlockBuffer;
        if (buffer != nullptr) {
            if (shape_obj->mSplitBlockBuffer)
                buffer += shape_obj->mNumSubMesh * shape_index + sub_mesh_index;
            else
                buffer += sub_mesh_index;
        }
    }

    return buffer;
}

}  // namespace

// NON_MATCHING: the block buffer's null check is emitted before the split check; the logic is
// identical.
void* ShapeObj::Map(nn::g3d::ShapeObj* shape_obj, s32 shape_index, s32 sub_mesh_index) {
    return getBlockBuffer(shape_obj, shape_index, sub_mesh_index)->Map();
}

// NON_MATCHING: the block buffer's null check is emitted before the split check; the logic is
// identical.
void ShapeObj::FlushAndUnmap(nn::g3d::ShapeObj* shape_obj, s32 shape_index, s32 sub_mesh_index) {
    getBlockBuffer(shape_obj, shape_index, sub_mesh_index)->FlushMappedRange(0, 0x100);
    getBlockBuffer(shape_obj, shape_index, sub_mesh_index)->Unmap();
}

}  // namespace agl::g3d
