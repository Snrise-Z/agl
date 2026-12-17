#include "driver/aglNVNsampler.h"

#include <nvn/nvn_FuncPtrInline.h>

#include "driver/aglNVNMgr.h"

namespace agl::driver {

NVNsampler_::NVNsampler_() : mTextureHandle(0), mSamplerId(-1) {}

NVNsampler_::~NVNsampler_() {
    releaseSampler();
}

NVNsampler_::NVNsampler_(const NVNsampler_& other)
    : mTextureHandle(other.mTextureHandle), mSamplerId(other.mSamplerId) {
    if (mSamplerId != -1)
        NVNMgr::instance()->countupSampler(mSamplerId);
}

NVNsampler_& NVNsampler_::operator=(const NVNsampler_& other) {
    releaseSampler();
    mTextureHandle = other.mTextureHandle;
    mSamplerId = other.mSamplerId;

    if (mSamplerId != -1)
        NVNMgr::instance()->countupSampler(mSamplerId);

    return *this;
}

void NVNsampler_::releaseSampler() {
    if (mSamplerId != -1) {
        NVNMgr::instance()->releaseSampler(mSamplerId);
        mSamplerId = -1;
    }
}

// NON_MATCHING: the old sampler id is kept in a register across the equality test instead of
// being reloaded from the object afterwards; the compared values are identical.
bool NVNsampler_::registerSampler(const NVNsampler& sampler, const char* name) {
    const s32 old_id = mSamplerId;
    if (old_id != -1) {
        if (NVNMgr::instance()->isEqual(old_id, sampler))
            return false;
        releaseSampler();
    }

    mSamplerId = NVNMgr::instance()->registerSampler(&sampler, name);
    return old_id != mSamplerId;
}

void NVNsampler_::updateTextureId(s32 texture_id) {
    mTextureHandle = mSamplerId != -1 ?
                         nvnDeviceGetTextureHandle(GraphicsDriverMgr::instance()->getNVNDevice(),
                                                   texture_id, mSamplerId) :
                         0;
}

}  // namespace agl::driver
