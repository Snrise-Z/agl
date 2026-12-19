#pragma once

#include <basis/seadTypes.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "postfx/aglAutoExposureVtx.h"

namespace agl::pfx {

/// The vertex and index buffers the auto exposure histogram debug view is drawn with.
class AutoExposureVtxStream {
public:
    void create(s32 num);

private:
    friend class AutoExposure;

    // The number of spiral vertices the histogram debug view is built with; the constructor's
    // default, AutoExposure::initialize() raises it to the number of points it actually sets up.
    s32 mVertexNum = 0x80;                         // 0x000
    VertexAttribute mVertexAttribute;              // 0x008
    GPUMemBlock<AutoExposureVtx> mVertexMemBlock;  // 0x1e8
    VertexBuffer mVertexBuffer;                    // 0x220
    GPUMemBlock<u16> mIndexMemBlock;               // 0x340
    IndexStream mIndexStream;                      // 0x378
};

KSYS_CHECK_SIZE_NX150(AutoExposureVtxStream, 0x3d8);

}  // namespace agl::pfx
