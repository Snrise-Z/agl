#include "g3d/aglShapeObj.h"

namespace agl::g3d {

// NON_MATCHING: the accessor tests the block buffer for null before the split flag, which hoists
// the null branch ahead of the split test; the logic is identical.
void* ShapeObj::Map(nn::g3d::ShapeObj* shape_obj, s32 view_index, s32 lod_level) {
    return shape_obj->GetBlockBuffer(view_index, lod_level)->Map();
}

// NON_MATCHING: the accessor tests the block buffer for null before the split flag, which hoists
// the null branch ahead of the split test; the logic is identical.
void ShapeObj::FlushAndUnmap(nn::g3d::ShapeObj* shape_obj, s32 view_index, s32 lod_level) {
    shape_obj->GetBlockBuffer(view_index, lod_level)->FlushMappedRange(0, 0x100);
    shape_obj->GetBlockBuffer(view_index, lod_level)->Unmap();
}

}  // namespace agl::g3d
