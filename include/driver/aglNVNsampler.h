#pragma once

#include <nvn/nvn.h>
#include <basis/seadTypes.h>

namespace agl::driver {

// A registered NVN sampler together with the texture handle built from it: the handle is the
// combination of the texture and the sampler that is bound to the shader.
class NVNsampler_ {
public:
    NVNsampler_();
    NVNsampler_(const NVNsampler_& other);
    ~NVNsampler_();

    void releaseSampler();
    bool registerSampler(const NVNsampler& sampler, const char* name);
    void updateTextureId(s32 texture_id);

    NVNsampler_& operator=(const NVNsampler_& other);

    u64 getTextureHandle() const { return mTextureHandle; }
    s32 getSamplerId() const { return mSamplerId; }

private:
    NVNtextureHandle mTextureHandle;  // 0x00
    s16 mSamplerId;                   // 0x08
};

}  // namespace agl::driver
