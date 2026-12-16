#include "driver/aglNVNtexture.h"

#include <cstring>
#include <nvn/nvn_FuncPtrInline.h>

#include "driver/aglNVNMgr.h"

namespace agl::driver {

NVNtexture_::NVNtexture_() : mTextureID(-1) {
    memset(&mTexture, 0, sizeof(mTexture));
}

NVNtexture_::~NVNtexture_() {
    releaseTexture();
}

void NVNtexture_::releaseTexture() {
    if (mTextureID != -1 && NVNMgr::instance()->releaseTexture(mTextureID) && (mFlags & 1)) {
        nvnTextureFinalize(&mTexture);
        mFlags &= ~1;
    }
    mTextureID = -1;
}

NVNtexture_::NVNtexture_(const NVNtexture_& other) {
    mTexture = other.mTexture;
    mTextureID = other.mTextureID;
    mFlags = other.mFlags;

    if (mTextureID != -1 && !NVNMgr::instance()->countupTexture(mTextureID)) {
        mFlags |= 1;
        mTextureID = NVNMgr::instance()->registerTexture(&mTexture, nullptr, "copy");
    }
}

NVNtexture_& NVNtexture_::operator=(const NVNtexture_& other) {
    releaseTexture();
    mTexture = other.mTexture;
    mTextureID = other.mTextureID;
    mFlags = other.mFlags;

    if (mTextureID != -1 && !NVNMgr::instance()->countupTexture(mTextureID)) {
        mFlags |= 1;
        mTextureID = NVNMgr::instance()->registerTexture(&mTexture, nullptr, "copy");
    }
    return *this;
}

bool NVNtexture_::registerTexture(const NVNtexture* texture, const NVNtextureView* texture_view,
                                  const char* name, bool is_owner) {
    if (texture != nullptr) {
        if (NVNMgr::isEqual(*texture, mTexture))
            return false;

        releaseTexture();
        mFlags = is_owner ? (mFlags | 1) : (mFlags & ~1);
        mTextureID = NVNMgr::instance()->registerTexture(texture, texture_view, name);
        mTexture = *texture;
        return true;
    }

    if (texture_view == nullptr)
        return false;

    NVNMgr::instance()->releaseTexture(mTextureID);
    mTextureID = NVNMgr::instance()->registerTexture(&mTexture, texture_view, name);
    return true;
}

void NVNtexture_::setDirect(const NVNtexture& texture, int texture_id) {
    releaseTexture();
    mTexture = texture;
    mTextureID = texture_id;
    mFlags &= ~1;

    if (texture_id != -1 && !NVNMgr::instance()->countupTexture(texture_id)) {
        mFlags |= 1;
        mTextureID = NVNMgr::instance()->registerTexture(&mTexture, nullptr, "copy");
    }
}

void NVNtexture_::setReference_() const {
    if (mTextureID == -1)
        return;

    NVNMgr* mgr = NVNMgr::instance();
    s32 index = mTextureID - mgr->mTextureIdBase;
    NVNMgr::TextureTableEntry* entry =
        static_cast<u32>(mgr->mTextureNum) > static_cast<u32>(index) ? &mgr->mTextureTable[index] :
                                                                       mgr->mTextureTable;
    entry->mFlags |= 2;
}

}  // namespace agl::driver
