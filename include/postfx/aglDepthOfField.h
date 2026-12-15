#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <math/seadVector.h>

#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Graphics/aglVertexAttribute.h"
#include "KingSystem/Graphics/aglVertexBuffer.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglGPUMemBlock.h"
#include "environment/aglEnvObj.h"
#include "postfx/aglDepthOfFieldParameter.h"
#include "utility/aglContextParameterBufferImpl.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterIO.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl::pfx {

/// The depth of field post effect.
class DepthOfField : public utl::ContextParameterBufferImpl {
public:
    class Context;

    /// One vertex of a full-screen depth-of-field pass.
    // TODO: the vertex layout has not been decompiled yet.
    struct Vertex;

    /// A per-shape sub-object that holds the shape parameters of one vignetting layer.
    class TempVignetting : public utl::IParameterObj {
    public:
        TempVignetting(DepthOfField* owner, s32 index, const sead::SafeString& name);

        bool preWrite_() const override;
        void postRead_() override;

        utl::Parameter<s32> mType;              // 0x30
        utl::Parameter<sead::Vector2f> mRange;  // 0x50
        utl::Parameter<sead::Vector2f> mScale;  // 0x70
        utl::Parameter<sead::Vector2f> mTrans;  // 0x90
        DepthOfField* mOwner;                   // 0xb0
        s32 mIndex;                             // 0xb8
    };

    KSYS_CHECK_SIZE_NX150(TempVignetting, 0xc0);

    DepthOfField();
    ~DepthOfField();

    void initialize(s32 index, sead::Heap* heap);
    void postRead_();

    DepthOfFieldParameter mParameter;                         // 0x30
    sead::Buffer<Context> mContexts;                          // 0x5b8
    sead::Buffer<DepthOfFieldParameter*> mContextParameters;  // 0x5c8
    sead::Buffer<DepthOfFieldParameter> mParameterBuffer;     // 0x5d8
    utl::IParameterIO mParameterIO;                           // 0x5e8
    u8 _7b8[0x7c8 - 0x7b8];                                   // 0x7b8
    TextureSampler mTextureSampler;                           // 0x7c8
    u8 _938[0x950 - 0x938];                                   // 0x938
    utl::DebugTexturePage mDebugTexturePage;                  // 0x950
    GPUMemBlock<u32> mXXXMemBlock0;                           // 0xb90
    GPUMemBlock<u16> mXXXMemBlock1;                           // 0xbc8
    VertexBuffer mVertexBuffer0;                              // 0xc00
    VertexAttribute mVertexAttribute0;                        // 0xd20
    IndexStream mIndexStream0;                                // 0xf00
    GPUMemBlock<u32> mXXXMemBlock2;                           // 0xf60
    GPUMemBlock<u16> mXXXMemBlock3;                           // 0xf98
    VertexBuffer mVertexBuffer1;                              // 0xfd0
    VertexAttribute mVertexAttribute1;                        // 0x10f0
    IndexStream mIndexStream1;                                // 0x12d0
    bool mIsXXX;                                              // 0x1330
    utl::Parameter<bool> mXXX;                                // 0x1338
    TempVignetting mVignetting0;                              // 0x1358
    TempVignetting mVignetting1;                              // 0x1418
};

KSYS_CHECK_SIZE_NX150(DepthOfField, 0x14d8);

/// The environment object that owns a depth of field effect. Its definition is not needed yet.
class DepthOfFieldObj : public env::EnvObj {
public:
    static const env::TypeInfo* sTypeInfo;
};

}  // namespace agl::pfx
