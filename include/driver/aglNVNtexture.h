#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>

namespace agl::driver {

class NVNtexture_ {
public:
    NVNtexture_();
    NVNtexture_(const NVNtexture_& other);
    ~NVNtexture_();

    void releaseTexture();
    void updateTexId_(s32 newID);
    NVNtexture_& operator=(const NVNtexture_& other);
    bool registerTexture(const NVNtexture*, const NVNtextureView*, const char*, bool);

    void setDirect(const NVNtexture& texture, int texture_id);
    void setReference_() const;

private:
    NVNtexture mTexture;  // 0x00
    s32 mTextureID;       // 0xc0
    // Bit 0 is set while this object owns the NVN texture, i.e. the texture has to be finalized
    // when it is released.
    u8 mFlags = 0;  // 0xc4
    u8 _c5;         // 0xc5
    u8 _c6;         // 0xc6
    u8 _c7;         // 0xc7
};

static_assert(sizeof(NVNtexture_) == 0xc8);

}  // namespace agl::driver
