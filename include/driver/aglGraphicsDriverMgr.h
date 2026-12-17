#pragma once

#include <nn/gfx/gfx_Types.h>
#include <nvn/nvn.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
class DisplayList;
}  // namespace agl

namespace agl::driver {

class GraphicsDriverMgr : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(GraphicsDriverMgr)
public:
    GraphicsDriverMgr();
    virtual ~GraphicsDriverMgr();

    virtual void dumpInfo() const;
    void waitDrawDone() const;
    virtual void waitDrawDone(agl::DrawContext* draw_context) const;
    void setPointLimits(agl::DrawContext* draw_context, float min, float max) const;
    void setPointSize(agl::DrawContext* draw_context, float point_size) const;
    void setLineWidth(agl::DrawContext* draw_context, float line_width) const;

    agl::DisplayList* getDefaultCommandBuffer();
    nn::gfx::Device* getDevice() const { return mDevice; }
    NVNdevice* getNVNDevice() const { return mNVNDevice; }
    NVNqueue* getNVNQueue() const { return mNVNQueue; }

#ifdef SEAD_DEBUG
    void listenPropertyEvent(const sead::hostio::PropertyEvent* event) override;
    void genMessage(sead::hostio::Context* context) override;
#endif

protected:
    void initialize_(sead::Heap* heap);

private:
    agl::DisplayList* mDefaultCommandBuffer;  // 0x28
    nn::gfx::Device* mDevice;                 // 0x30
    NVNdevice* mNVNDevice;                    // 0x38
    NVNqueue* mNVNQueue;                      // 0x40
};

static_assert(sizeof(GraphicsDriverMgr) == 0x48);

}  // namespace agl::driver
