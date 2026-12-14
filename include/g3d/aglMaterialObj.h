#pragma once

#include <basis/seadTypes.h>

namespace nn::gfx {
class ResTexture;
}

namespace nn::g3d {
class MaterialObj;
}

namespace agl::g3d {

/// Provides access to the texture slots of a g3d runtime material object.
class MaterialObj {
public:
    static nn::gfx::ResTexture* GetResTexture(const nn::g3d::MaterialObj*, s32 index);
    static nn::gfx::ResTexture* GetResTexture(nn::g3d::MaterialObj*, s32 index);
    static const char* GetResTextureName(const nn::g3d::MaterialObj*, s32 index);
    static void SetResTexture(nn::g3d::MaterialObj*, s32 index, nn::gfx::ResTexture*);
    static void ClearTexture(nn::g3d::MaterialObj*);
    static void* Map(nn::g3d::MaterialObj*, s32 index);
    static void FlushAndUnmap(nn::g3d::MaterialObj*, s32 index);
};

}  // namespace agl::g3d
