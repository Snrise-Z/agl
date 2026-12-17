#include "utility/aglTextureDataInitializerRAW.h"

#include <cstring>

#include "common/aglTextureData.h"
#include "driver/aglNVNMgr.h"

namespace agl {

// NON_MATCHING: the by-value address argument is copied to the stack in a different field order,
// but the same address is passed to setImagePtr.
void TextureDataInitializerRAW::initialize(TextureData* texture_data, GPUMemVoidAddr addr, u64 size,
                                           TextureFormat format, s32 width, s32 height,
                                           sead::Heap* heap) {
    texture_data->initialize_(TextureType::cTextureType_2D, format, width, height, 1, 1,
                              TextureAttribute(0), MultiSampleType(0), true);
    texture_data->setImagePtr(addr, 0);
    texture_data->flushCPUCache();
    driver::NVNMgr::instance()->toTile(texture_data);
}

// NON_MATCHING: register allocation only; the image alignment offset is kept live across the
// memory-pool map call differently, but the same addresses are compared and copied.
void TextureDataInitializerRAW::copyTileImage(TextureData* texture_data, ConstGPUMemVoidAddr addr,
                                              u32 size) {
    // GPUMemVoidAddr and GPUMemAddrBase describe the same address.
    const GPUMemAddrBase& image_addr =
        reinterpret_cast<const GPUMemAddrBase&>(texture_data->mImageAddr);
    const GPUMemAddrBase& src_addr = reinterpret_cast<const GPUMemAddrBase&>(addr);

    if (image_addr.getAlignmentAddress() != src_addr.getAlignmentAddress())
        memcpy(image_addr.getAlignmentAddress(), src_addr.getAlignmentAddress(),
               texture_data->mSurface.mStorageSize);

    texture_data->flushCPUCache();
    driver::NVNMgr::instance()->toTile(texture_data);
}

}  // namespace agl
