#include "KingSystem/Graphics/aglFxOccludedEffectMgr.h"

#include <nn/g3d/g3d_ResFile.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>
#include <nn/util/util_ResDic.h>

#include "g3d/aglNW4FToNN.h"
#include "g3d/aglTextureDataInitializerG3D.h"

namespace agl::fx {

bool OccludedEffectMgr::Resource::setupWithBinary(void* binary, const sead::SafeString& name) {
    if (mBinary != nullptr) {
        nn::g3d::ResFile* res_file = nn::g3d::ResFile::ResCast(mBinary);
        g3d::ResFile::Cleanup(res_file);
    }

    mHasEmbeddedAglofx = false;
    mBinary = binary;

    nn::g3d::ResFile* res_file = nn::g3d::ResFile::ResCast(binary);
    g3d::ResFile::Setup(res_file);

    mName.copy(name);

    s32 num_tex_info = g3d::ResFile::GetTextureCount(res_file);
    if (num_tex_info > mTexInfo.size())
        num_tex_info = mTexInfo.size();
    mNumTexInfo = num_tex_info;
    for (s32 i = 0; i < mNumTexInfo; ++i) {
        nn::gfx::ResTexture& res_texture = g3d::ResFile::GetTexture(res_file, i);
        g3d::TextureDataInitializerG3D::initialize(&mTexInfo[i].mTextureData, res_texture);
        mTexInfo[i].mSampler.applyTextureData(mTexInfo[i].mTextureData);
        mTexInfo[i].mName.copy(sead::SafeString(res_texture.ToData().pName.Get()->GetData()));
    }

    const u16 num_embedded_files = res_file->mExternalFileCount;
    for (s32 i = 0; i < num_embedded_files; ++i) {
        const nn::util::ResDic* dic =
            reinterpret_cast<const nn::util::ResDic*>(res_file->mEmbeddedFilesDictOffset);
        const char* embedded_file_name = dic != nullptr ? dic->GetKey(i).data() : nullptr;
        sead::FixedSafeString<256> embedded_name(embedded_file_name);
        if (embedded_name.findIndex(".baglofx") >= 0) {
            mHasEmbeddedAglofx = true;
            mEmbeddedFile = reinterpret_cast<void*>(res_file->mEmbeddedFilesOffset + i * 0x10);
            mAglofxName.copy(embedded_name);
            mAglofxName.chop(sead::SafeString("baglofx").calcLength());
            mAglofxName.append(sead::SafeString("aglofx"));
        }
    }

    return true;
}

}  // namespace agl::fx
