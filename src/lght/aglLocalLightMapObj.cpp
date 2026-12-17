#include "lght/aglLocalLightMapObj.h"

#include "detail/aglRootNode.h"

namespace agl::lght {

LocalLightMapObj::CreateArg::CreateArg() : mLightMapSize(0x20), mMipLevelNum(0) {}

LocalLightMapObj::CreateArg::~CreateArg() = default;

LocalLightMapObj::LocalLightMapObj() {
    mName.format("local_lightmap_%p", this);
    // Runs the string's termination pass so the hostio name is ready for display.
    mName.cstr();
    detail::RootNode::setNodeMeta(this, "Icon=LIGHT");
}

LocalLightMapObj::~LocalLightMapObj() {
    destroyBuffer();
}

bool LocalLightMapObj::setLightMapInfo(s32 index, s32 light_map_index, s32 mip_level,
                                       f32 intensity) {
    const LightMapInfo& info = mLightMapInfo[index];
    if (info.mLightMapIndex != light_map_index || info.mMipLevel != mip_level ||
        info.mIntensity != intensity) {
        mLightMapInfo[index].mLightMapIndex = static_cast<s8>(light_map_index);
        mLightMapInfo[index].mMipLevel = static_cast<s8>(mip_level);
        mLightMapInfo[index].mIntensity = intensity;
        return true;
    }

    return false;
}

bool LocalLightMapObj::setSHInfo(s32 index, s32 value, f32 intensity) {
    if (index != 0)
        return false;

    if (mSHInfoIndex != value || mSHInfoValue != intensity) {
        mSHInfoIndex = static_cast<s8>(value);
        mSHInfoValue = intensity;
        return true;
    }

    return false;
}

void LocalLightMapObj::setBufferIndex(s32 buffer_index) {
    const u8 index = static_cast<u8>(buffer_index);

    mBlock0.mViewIndex = index;
    const GPUMemAddrBase addr0(mBlock0.mMemAddr, mBlock0.mViewStride * index * mBlock0.mStride);
    mBlock0.mGpuAddr = addr0.getAlignmentAddress();

    mBlock1.mViewIndex = index;
    const GPUMemAddrBase addr1(mBlock1.mMemAddr, mBlock1.mViewStride * index * mBlock1.mStride);
    mBlock1.mGpuAddr = addr1.getAlignmentAddress();
}

bool LocalLightMapObj::updateSHDataId(s32 id) {
    if (mSHDataId == id)
        return false;

    mSHDataId = id;
    return true;
}

}  // namespace agl::lght
