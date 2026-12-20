#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include "KingSystem/Graphics/aglDebugTexturePage.h"
#include "KingSystem/Graphics/aglTextureSampler.h"
#include "KingSystem/Utils/Types.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"

namespace sead {
class Heap;
class Viewport;
}  // namespace sead

namespace agl {

class DrawContext;

namespace fctr {

/// Keeps copies of previously rendered frames around so that the scene does not have to be
/// rendered on every frame.
class FrameRateControlBuffer : public sead::hostio::Node {
public:
    /// What the buffer does with a frame on the current frame.
    enum class State : u8 {
        /// The buffer is not used at all.
        cState_Unused = 0,
        /// The captured frame is drawn instead of rendering the scene.
        cState_UseBuffer = 1,
        /// The rendered frame is captured into the buffer.
        cState_CaptureFrame = 2,
    };

    /// One buffered frame: the captured texture and the render target holding it.
    struct Frame {
        agl::TextureData* mpTextureData;            // 0x000
        agl::TextureSampler mTextureSampler;        // 0x008
        agl::RenderBuffer mRenderBuffer;            // 0x178
        agl::RenderTargetColor mRenderTargetColor;  // 0x1e0
        State mState;                               // 0x358
        /// Index of the frame within the cycle of mFrameDivisor frames that gets captured here.
        /// Negative while no index was assigned to this frame, which disables the buffer.
        s8 mFrameIndex;    // 0x359
        u8 mReserved = 0;  // 0x35a

        /// What the buffer does with this frame on the current frame.
        State getState() const { return mState; }
    };
    KSYS_CHECK_SIZE_NX150(Frame, 0x360);

    FrameRateControlBuffer();
    virtual ~FrameRateControlBuffer();

    void initialize(s32 num, sead::Heap* heap, sead::Heap* debug_heap);
    void updateFrame();
    void update(agl::DrawContext* draw_context, s32 index, const agl::RenderBuffer& render_buffer,
                const sead::Viewport& viewport);
    void draw(agl::DrawContext* draw_context, s32 index, const agl::RenderBuffer& render_buffer,
              const sead::Viewport& viewport);

    /// The buffered frame at the given index.
    const Frame& getFrame(s32 index) const { return mFrames[index]; }

private:
    sead::Buffer<Frame> mFrames;  // 0x008
    u8 mFrameCount = 0;           // 0x018
    /// Number of frames in one cycle of the frame rate control; below two the buffer is unused.
    u8 mFrameDivisor = 1;                          // 0x019
    agl::utl::DebugTexturePage mDebugTexturePage;  // 0x020
};
KSYS_CHECK_SIZE_NX150(FrameRateControlBuffer, 0x260);

}  // namespace fctr
}  // namespace agl
