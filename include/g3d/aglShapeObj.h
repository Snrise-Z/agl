#pragma once

#include <nn/g3d/g3d_ShapeObj.h>
#include <basis/seadTypes.h>

namespace agl::g3d {

/// Helpers for nn::g3d::ShapeObj.
class ShapeObj {
public:
    static void* Map(nn::g3d::ShapeObj* shape_obj, s32 view_index, s32 lod_level);
    static void FlushAndUnmap(nn::g3d::ShapeObj* shape_obj, s32 view_index, s32 lod_level);
};

}  // namespace agl::g3d
