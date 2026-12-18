#include "utility/aglScreenShotMgr.h"

#include <basis/seadNew.h>
#include <filedevice/nin/seadNinHostIOFileDevice.h>
#include <filedevice/seadFileDevice.h>
#include <filedevice/seadFileDeviceMgr.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>
#include <time/seadDateTime.h>

#include "common/aglDrawContext.h"
#include "detail/aglFileIOMgr.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglImageFilter2D.h"

namespace agl::utl {

namespace {

// Names of the file formats a screenshot may be saved as, used to build the file dialog filter
// string for a debug capture.
const char* const cFormatName[] = {"tga", "jpg"};

// Title and filter of the file dialog the debug capture asks the user to save the screenshot from.
const char* const cCaptureFileNameFormat =
    "FileName = capture, Mode = Save, Id = gsys_screen_shor_mgr, Filter = "
    "%sファイル(*.%s)|*.%s|すべてのファイル(*.*)|*.*";

}  // namespace

SEAD_SINGLETON_DISPOSER_IMPL(ScreenShotMgr)

// NON_MATCHING: only code generation differs. The constructor stores exactly the same values to
// the same members; the compiler emits the independent initialisation stores in a different order.
ScreenShotMgr::ScreenShotMgr() : mName(""), mTvFileName(""), mDrcFileName("") {}

ScreenShotMgr::~ScreenShotMgr() {
    if (mTvTexture)
        DynamicTextureAllocator::instance()->free(mTvTexture);
    if (mDrcTexture)
        DynamicTextureAllocator::instance()->free(mDrcTexture);
    if (mDebugTexturePage) {
        delete mDebugTexturePage;
        mDebugTexturePage = nullptr;
    }
}

void ScreenShotMgr::initialize(sead::Heap* heap) {
    mHeap = heap;

    mRenderBuffer.setRenderTargetColor(0, &mRenderTargetColor);

    mDebugTexturePage = new (heap, 8) DebugTexturePage();
    mDebugTexturePage->setUp(1, sead::SafeString("ScreenShotMgr"), heap);
}

void ScreenShotMgr::calc() {
    mIsCapturing = false;

    if (mTvReserved || mDrcReserved)
        return;

    if (mRequest)
        mRequest = nullptr;
}

void ScreenShotMgr::reserveCapture(bool tv, agl::TextureDataSerializerTGA::TGAFormat format,
                                   const sead::SafeString& name, sead::Heap* heap,
                                   bool time_stamp) {
    reserveCapture_(tv, format, name, heap, false, time_stamp);
}

void ScreenShotMgr::reserveCaptureWithDebugHeap(bool tv,
                                                agl::TextureDataSerializerTGA::TGAFormat format,
                                                const sead::SafeString& name, bool time_stamp) {
    reserveCapture_(tv, format, name, nullptr, true, time_stamp);
}

void ScreenShotMgr::reserveCapture_(bool tv, agl::TextureDataSerializerTGA::TGAFormat format,
                                    const sead::SafeString& name, sead::Heap* heap,
                                    bool use_debug_heap, bool time_stamp) {
    if (tv) {
        mTvReserved = true;
        mTvFormat = format;
        mTvHeap = heap;
        mUseDebugHeap = use_debug_heap;
        mTvTimeStamp = time_stamp;
        mTvFileName = name;
    } else {
        mDrcReserved = true;
        mDrcFormat = format;
        mDrcHeap = heap;
        mUseDebugHeap = use_debug_heap;
        mDrcTimeStamp = time_stamp;
        mDrcFileName = name;
    }
}

// NON_MATCHING: only code generation differs. The timestamp is built from the same calendar
// fields and appended with the same format; the compiler schedules the string operations and
// allocates the temporaries to different stack slots.
void ScreenShotMgr::addTimeStamp_(sead::FixedSafeString<256>* out, sead::SafeStringBase<char> base,
                                  bool tv) const {
    sead::DateTime date_time;
    date_time.setNow();

    sead::CalendarTime calendar_time;
    date_time.getCalendarTime(&calendar_time);

    sead::FormatFixedSafeString<256> stamp("_%04d", calendar_time.getDate().mYear.getValue());
    s32 idx = base.rfindIndex(stamp);

    bool has_suffix = false;
    if (idx > 0) {
        sead::FixedSafeString<256> rest(base.getPart(idx));
        has_suffix = rest.calcLength() == 0x15 &&
                     (rest.findIndex("tc.tga") != -1 || rest.findIndex("dc.tga") != -1 ||
                      rest.findIndex("tp.tga") != -1 || rest.findIndex("dp.tga") != -1);
    }

    if (!has_suffix)
        idx = base.rfindIndex(".tga");

    if (idx < 1)
        *out = sead::SafeString("capture");
    else
        out->copy(base, idx);

    out->appendWithFormat(
        "_%04d_%02d%02d_%02d%02d%02d%s.tga", calendar_time.getDate().mYear.getValue(),
        calendar_time.getDate().mMonth.getValueOneOrigin(), calendar_time.getDate().mDay.getValue(),
        calendar_time.getTime().mHour.getValue(), calendar_time.getTime().mMinute.getValue(),
        calendar_time.getTime().mSecond.getValue(), tv ? "tp" : "dp");
}

void ScreenShotMgr::captureTV(agl::DrawContext* draw_context) {
    if (!mTvReserved)
        return;
    if (mIsCapturing)
        return;

    capture_(draw_context, mTvRenderBuffer, mTvFormat, mTvFileName, mTvHeap, mTvTimeStamp);

    mTvReserved = false;
    mTvTimeStamp = false;
}

void ScreenShotMgr::captureDRC(agl::DrawContext* draw_context) {
    if (!mDrcReserved)
        return;
    if (mIsCapturing)
        return;

    capture_(draw_context, mDrcRenderBuffer, mDrcFormat, mDrcFileName, mDrcHeap, mDrcTimeStamp);

    mDrcReserved = false;
    mDrcTimeStamp = false;
}

// NON_MATCHING: only code generation differs. The same texture is allocated, sampled, drawn and
// released; the compiler allocates registers and stack slots differently and schedules the
// independent member stores of the render buffer in a different order.
bool ScreenShotMgr::capture_(agl::DrawContext* draw_context, RenderBuffer* render_buffer,
                             agl::TextureDataSerializerTGA::TGAFormat format,
                             const sead::SafeString& name, sead::Heap* heap, bool time_stamp) {
    if (!heap)
        heap = mHeap;

    RenderTargetColor* render_target = render_buffer->getRenderTargetColor(0);
    render_target->invalidateGPUCache(draw_context);
    driver::GraphicsDriverMgr::instance()->waitDrawDone(draw_context);

    bool result;
    if (mCaptureToTexture && mMode >= static_cast<u32>(Mode::cMode_TextureTV)) {
        result = captureToTexture_(draw_context, render_target);
    } else {
        const u32 width = sead::Mathu::max(render_target->getWidth(), u32(1));
        const u32 height =
            sead::Mathi::max(render_target->getMinHeight_(), render_target->getHeight());

        TextureData* texture = DynamicTextureAllocator::instance()->allocWithoutContext(
            draw_context, "screen_shot", TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, width,
            height, 1, nullptr, static_cast<DynamicTextureAllocator::AllocateType>(2), true, false);
        texture->invalidateCPUCache();
        mTextureSampler.applyTextureData(*render_target);
        mRenderTargetColor.applyTextureData(*texture);

        mRenderBuffer.setVirtualSize(
            sead::Vector2f(static_cast<f32>(width), static_cast<f32>(height)));
        mRenderBuffer.setPhysicalArea(0.0f, 0.0f, static_cast<f32>(width),
                                      static_cast<f32>(height));

        sead::Viewport viewport(mRenderBuffer);
        viewport.apply(draw_context, mRenderBuffer);
        mRenderBuffer.bind(draw_context);

        sead::GraphicsContext graphics_context;
        graphics_context.setDepthTestEnable(false);
        graphics_context.setDepthWriteEnable(false);
        graphics_context.setBlendEnable(0, false);
        graphics_context.apply(draw_context);

        if (!mGammaCorrect || mForceNoGamma)
            ImageFilter2D::drawTextureQuadTriangle(draw_context, mTextureSampler);
        else
            ImageFilter2D::drawTextureGammaQuadTriangle(draw_context, mTextureSampler, 0.45454544f);

        mRenderTargetColor.invalidateGPUCache(draw_context);
        driver::GraphicsDriverMgr::instance()->waitDrawDone(draw_context);

        sead::FixedSafeString<256> file_name(sead::SafeString::cEmptyString);
        sead::FixedSafeString<256> base_name;
        if (time_stamp) {
            base_name.format(cCaptureFileNameFormat, cFormatName[mFormatIndex],
                             cFormatName[mFormatIndex], cFormatName[mFormatIndex]);
        } else {
            file_name = name;
        }

        if (mMode == static_cast<u32>(Mode::cMode_Save) && mCaptureToTexture) {
            base_name = file_name;
            addTimeStamp_(&file_name, base_name, mTvReserved);
        }

        result = captureToFile_(draw_context, texture, format, file_name, heap);
        DynamicTextureAllocator::instance()->free(texture);
    }

    mCaptureToTexture = false;
    return result;
}

// NON_MATCHING: only code generation differs. The same temporary texture is allocated and stored
// for the captured display; the compiler keeps the allocator instance and the texture in different
// registers and orders two independent stack stores differently.
bool ScreenShotMgr::captureToTexture_(agl::DrawContext* draw_context,
                                      const agl::TextureData* texture) const {
    if (mMode == static_cast<u32>(Mode::cMode_TextureTV)) {
        if (mTvTexture)
            DynamicTextureAllocator::instance()->free(mTvTexture);
    }
    if (mMode == static_cast<u32>(Mode::cMode_TextureDRC)) {
        if (mDrcTexture)
            DynamicTextureAllocator::instance()->free(mDrcTexture);
    }

    const u32 width = sead::Mathu::max(texture->getWidth(), u32(1));
    const TextureFormat format = texture->getTextureFormat();
    const u32 height =
        sead::Mathi::max(texture->getMinHeight_(), static_cast<s32>(texture->getHeight()));

    TextureData* new_texture = DynamicTextureAllocator::instance()->allocWithoutContext(
        draw_context, "screen_shot", format, width, height, 1, nullptr,
        static_cast<DynamicTextureAllocator::AllocateType>(3), true, false);

    if (!new_texture) {
        sead::FormatFixedSafeString<1024> msg("Error!!\n一時テクスチャの確保に失敗しました。");
        return false;
    }

    texture->copyTo(draw_context, new_texture, 0, 0);

    if (mMode == static_cast<u32>(Mode::cMode_TextureTV))
        mTvTexture = new_texture;
    else if (mMode == static_cast<u32>(Mode::cMode_TextureDRC))
        mDrcTexture = new_texture;
    else
        DynamicTextureAllocator::instance()->free(new_texture);

    return true;
}

// NON_MATCHING: only code generation differs. The emptiness test (the shared empty string or zero
// length) computes the same result, but the original folds the shared empty string's pointer to a
// constant and emits the length call's termination assurance before the pointer comparison; this
// build loads the pointer at run time and performs the comparison first, which also shifts the
// failure block and the materialisation of the return value.
bool ScreenShotMgr::captureToFile_(agl::DrawContext* draw_context, agl::TextureData* texture,
                                   agl::TextureDataSerializerTGA::TGAFormat format,
                                   const sead::SafeString& name, sead::Heap* heap) {
    TextureDataSerializeInfo info;

    const u32 width = sead::Mathu::max(texture->getWidth(), u32(1));
    const u32 height = sead::Mathi::max(texture->getMinHeight_(), texture->getHeight());

    CaptureParam param;
    param.mName = name;
    param.mFormatIndex = mFormatIndex;
    param.mGamma = mGamma;
    param.mWidth = width;
    param.mHeight = height;
    param.mGammaCorrect = mGammaCorrect;
    param.mFormat = format;
    param.mInfo = &info;

    bool serialized;
    if (mUseDebugHeap)
        serialized = TextureDataSerializerTGA::serializeWithDebugHeap(draw_context, &info, format,
                                                                      true, *texture, heap);
    else
        serialized = TextureDataSerializerTGA::serialize(draw_context, &info, format, true,
                                                         *texture, heap, heap);
    if (!serialized)
        return false;

    if (mCaptureCallback && (mCallbackFlags & 1)) {
        param.mState = State::cState_Begin;
        mCaptureCallback->invoke(&param);
    }

    if (name.cstr() == sead::SafeStringBase<char>::cEmptyString.getStringTop() ||
        name.calcLength() == 0) {
        delete info.mBuffer;
        return false;
    }

    sead::FileHandle file;
    sead::FileDevice* device = detail::FileIOMgr::instance()->mFileDevice->tryOpen(
        &file, name, sead::FileDevice::cFileOpenFlag_WriteOnly, 0);
    if (!device) {
        if (mCaptureToTexture) {
            sead::FormatFixedSafeString<1024> msg(
                "Error!!\n%s\nファイルを開けませんでした。\n"
                "デスクトップへの保存はできませんので、ほかのフォルダを選んでください。",
                name.cstr());
        }
        delete info.mBuffer;
        return false;
    }

    u32 written = 0;
    device->tryWrite(&written, &file, info.mBuffer, info.mSize);
    device->tryClose(&file);
    delete info.mBuffer;

    if (mCaptureCallback && (mCallbackFlags & 2)) {
        param.mState = State::cState_End;
        mCaptureCallback->invoke(&param);
    }

    return true;
}

}  // namespace agl::utl
