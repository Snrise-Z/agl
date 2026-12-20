#pragma once

#include <basis/seadTypes.h>

namespace nn::g3d {
class ResFile;
}

namespace nn::gfx {
class ResTexture;
class ResTextureFile;
}  // namespace nn::gfx

namespace agl::g3d {

class ResFile {
public:
    static void Setup(nn::g3d::ResFile*);
    static void Cleanup(nn::g3d::ResFile*);
    static s32 GetTextureIndex(const nn::g3d::ResFile*, const char*);
    static s32 GetTextureCount(const nn::g3d::ResFile*);
    static nn::gfx::ResTexture& GetTexture(nn::g3d::ResFile*, s32);
    static nn::gfx::ResTexture& GetTexture(nn::g3d::ResFile*, const char*);
    static const char* GetTextureName(const nn::g3d::ResFile*, s32);
    static bool BindTexture(nn::g3d::ResFile*, const nn::g3d::ResFile*);

private:
    /// Looks up the texture file the resource stores as an embedded file.
    static nn::gfx::ResTextureFile* getResTextureFile(nn::g3d::ResFile*);
    static nn::gfx::ResTextureFile* getResTextureFile(const nn::g3d::ResFile*);
};

}  // namespace agl::g3d
