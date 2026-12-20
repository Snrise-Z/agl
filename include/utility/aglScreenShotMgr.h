#pragma once

#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadDelegate.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureDataSerializer.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class TextureData;

namespace utl {

/// Manages screenshot requests. A caller queues a capture with reserveCapture; the renderer
/// later calls captureTV/captureDRC, which trigger the actual capture through calc.
class ScreenShotMgr : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(ScreenShotMgr)
    ScreenShotMgr();
    virtual ~ScreenShotMgr();

public:
    /// Capture mode requested for the queued capture.
    enum class Mode {
        cMode_None = 0,
        cMode_Save = 1,  // capture to a file, appending a timestamp to the name
        cMode_TextureTV = 2,
        cMode_TextureDRC = 3,
    };

    /// State of a capture, reported to the capture callback.
    enum class State {
        cState_Begin = 0,
        cState_End = 1,
    };

    /// Parameters of the capture that is being written to a file, handed to the capture callback.
    struct CaptureParam {
        State mState;                                      // 0x00
        u32 mFormatIndex;                                  // 0x04
        sead::SafeStringBase<char> mName;                  // 0x08
        TextureDataSerializeInfo* mInfo;                   // 0x18
        f32 mGamma;                                        // 0x20
        u32 mWidth;                                        // 0x24
        u32 mHeight;                                       // 0x28
        agl::TextureDataSerializerTGA::TGAFormat mFormat;  // 0x2c
        bool mGammaCorrect;                                // 0x30
    };

    void initialize(sead::Heap* heap);
    void calc();

    void reserveCapture(bool tv, agl::TextureDataSerializerTGA::TGAFormat format,
                        const sead::SafeString& name, sead::Heap* heap, bool time_stamp);

    void reserveCaptureWithDebugHeap(bool tv, agl::TextureDataSerializerTGA::TGAFormat format,
                                     const sead::SafeString& name, bool time_stamp);

    void captureTV(agl::DrawContext* draw_context);
    void captureDRC(agl::DrawContext* draw_context);

    /// Sets whether the captured image is gamma corrected; gsys::SystemTask mirrors its
    /// CreateArg::mEnableGammaCorrect into this before the capture is calculated.
    void setGammaCorrect(bool gamma_correct) { mGammaCorrect = gamma_correct; }
    /// Whether a TV (resp. DRC) capture has been queued.
    bool isTvReserved() const { return mTvReserved; }
    bool isDrcReserved() const { return mDrcReserved; }
    /// The mode of the queued capture; see Mode. The class keeps the mode as a raw integer because
    /// the capture code compares it numerically.
    Mode getMode() const { return static_cast<Mode>(mMode); }
    /// The gamma value the captured image is corrected with.
    f32 getGamma() const { return mGamma; }
    /// The render buffer a TV (resp. DRC) capture reads the frame from.
    void setTvRenderBuffer(RenderBuffer* buffer) { mTvRenderBuffer = buffer; }
    void setDrcRenderBuffer(RenderBuffer* buffer) { mDrcRenderBuffer = buffer; }

private:
    void reserveCapture_(bool tv, agl::TextureDataSerializerTGA::TGAFormat format,
                         const sead::SafeString& name, sead::Heap* heap, bool use_debug_heap,
                         bool time_stamp);

    void addTimeStamp_(sead::FixedSafeString<256>* out, sead::SafeStringBase<char> base,
                       bool tv) const;

    bool capture_(agl::DrawContext* draw_context, RenderBuffer* render_buffer,
                  agl::TextureDataSerializerTGA::TGAFormat format, const sead::SafeString& name,
                  sead::Heap* heap, bool time_stamp);

    bool captureToTexture_(agl::DrawContext* draw_context, const agl::TextureData* texture) const;

    bool captureToFile_(agl::DrawContext* draw_context, agl::TextureData* texture,
                        agl::TextureDataSerializerTGA::TGAFormat format,
                        const sead::SafeString& name, sead::Heap* heap);

    sead::Heap* mHeap = nullptr;  // 0x28
    bool mTvReserved = false;     // 0x30
    bool mDrcReserved = false;    // 0x31
    bool mIsCapturing = false;    // 0x32
    agl::TextureDataSerializerTGA::TGAFormat mTvFormat =
        agl::TextureDataSerializerTGA::TGAFormat::cTGAFormat_32bit;  // 0x34
    agl::TextureDataSerializerTGA::TGAFormat mDrcFormat =
        agl::TextureDataSerializerTGA::TGAFormat::cTGAFormat_32bit;  // 0x38
    f32 mGamma = 1.0f;                                               // 0x3c
    bool mUseDebugHeap = false;                                      // 0x40
    sead::Heap* mTvHeap = nullptr;                                   // 0x48
    sead::Heap* mDrcHeap = nullptr;                                  // 0x50
    bool mTvTimeStamp = false;                                       // 0x58
    bool mDrcTimeStamp = false;                                      // 0x59
    u32 mValue5c = 2;                                                // 0x5c
    sead::FixedSafeString<256> mName;                                // 0x60
    sead::FixedSafeString<256> mTvFileName;                          // 0x178
    sead::FixedSafeString<256> mDrcFileName;                         // 0x290
    bool mGammaCorrect = false;                                      // 0x3a8
    TextureSampler mTextureSampler;                                  // 0x3b0
    RenderBuffer mRenderBuffer;                                      // 0x520
    RenderTargetColor mRenderTargetColor;                            // 0x588
    bool mCaptureToTexture = false;                                  // 0x700
    RenderBuffer* mTvRenderBuffer = nullptr;                         // 0x708
    RenderBuffer* mDrcRenderBuffer = nullptr;                        // 0x710
    sead::IDelegate1<CaptureParam*>* mCaptureCallback = nullptr;     // 0x718
    u8 _720[0x20];                                                   // 0x720
    u8 mCallbackFlags = 2;                                           // 0x740
    u32 mValue744 = 1;                                               // 0x744
    u32 mMode = 0;                                                   // 0x748
    u32 mFormatIndex = 0;                                            // 0x74c
    u32 mValue750 = 4;                                               // 0x750
    bool mForceNoGamma = false;                                      // 0x754
    DebugTexturePage* mDebugTexturePage = nullptr;                   // 0x758
    mutable TextureData* mTvTexture = nullptr;                       // 0x760
    mutable TextureData* mDrcTexture = nullptr;                      // 0x768
    void* mRequest = nullptr;                                        // 0x770
};

KSYS_CHECK_SIZE_NX150(ScreenShotMgr, 0x778);

}  // namespace utl
}  // namespace agl
