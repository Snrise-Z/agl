#include "utility/aglParameterIO.h"

#include <basis/seadRawPrint.h>
#include <heap/seadExpHeap.h>
#include <heap/seadHeap.h>
#include <prim/seadFormatPrint.h>
#include <time/seadCalendarTime.h>
#include <time/seadDateTime.h>

#include "Game/seadHostIOEventDispatcher.h"
#include "Game/seadHostIOPropertyEvent.h"
#include "Game/seadXmlDocument.h"
#include "Game/seadXmlElement.h"
#include "Game/seadXmlUtil.h"
#include "detail/aglFileIOMgr.h"
#include "detail/aglPrivateResource.h"

namespace agl::utl {

IParameterIO::IParameterIO() {
    mFlags = 1;
    mType = "xml";
    mVersion = 0;
    setParameterListName_("param_root");
}

IParameterIO::IParameterIO(const sead::SafeString& name, u32 version) {
    mFlags = 0;
    mType = name;
    mVersion = version;
    setParameterListName_("param_root");
}

// NON_MATCHING: the compiler schedules the heap name string setup and the parent heap lookup in
// a different order; the same calls are made with the same arguments.
bool IParameterIO::save(const sead::SafeString& path, u32 buffer_size) const {
    sead::Heap* parent = detail::PrivateResource::instance()->getDebugHeap();
    sead::ExpHeap* heap = sead::ExpHeap::create(0x400 + buffer_size, "agl::Debug::xml", parent, 8,
                                                sead::Heap::cHeapDirection_Forward, false);

    sead::XmlDocument* document = sead::XmlDocument::create(nullptr, heap, false, buffer_size);
    sead::XmlElement* root = document->getRootElement();
    writeHeader_(root, heap);

    sead::XmlElement* data = sead::XmlUtil::createBackChildAndSetupElement(root, "data", "", heap);
    writeToXML(data, heap);

    bool result = save_(path, document);
    heap->destroy();
    return result;
}

// NON_MATCHING: the compiler lays the temporary strings and format buffers out at different
// stack offsets.
void IParameterIO::writeHeader_(sead::XmlElement* element, sead::Heap* heap) const {
    element->setName("root");

    sead::XmlElement* header =
        sead::XmlUtil::createBackChildAndSetupElement(element, "header", "", heap);
    header->expandAttributeList(3, heap);
    header->addAttribute("type", mType, heap);

    sead::FormatFixedSafeString<1024> version("%d", mVersion);
    header->addAttribute("version", version, heap);

    sead::DateTime date_time(0);
    date_time.setNow();
    sead::CalendarTime calendar_time;
    date_time.getCalendarTime(&calendar_time);

    sead::FormatFixedSafeString<64> date(
        "time stamp : %4d/%02d/%02d %02d:%02d:%02d", calendar_time.getYear(),
        calendar_time.getMonth().getValueOneOrigin(), calendar_time.getDay(),
        calendar_time.getHour(), calendar_time.getMinute(), calendar_time.getSecond());
    header->addAttribute("date", date, heap);
}

bool IParameterIO::save_(const sead::SafeString& path, const sead::XmlDocument* document) const {
    detail::FileIOMgr::DialogArg arg;
    static_cast<sead::SafeString&>(arg) = mType;
    arg.mId = mType;
    arg.mPath = path;
    arg.mResultPath = const_cast<sead::FixedSafeString<256>*>(&mFilePath);

    if (!detail::FileIOMgr::instance()->save(*document, arg, 0x1000000))
        return false;

    if (mpEventListener) {
        sead::hostio::PropertyEvent event;
        event.mFlags = 0;
        event.mProperty = const_cast<IParameterIO*>(this);
        event.mName = mFilePath;
        mpEventListener->onFileIOEvent(&event);
    }
    return true;
}

// NON_MATCHING: the compiler keeps the saved file path in a register instead of a stack slot
// and materialises one global address differently.
bool IParameterIO::load(const sead::SafeString& path, bool dump) {
    detail::FileIOMgr::DialogArg arg;
    static_cast<sead::SafeString&>(arg) = mType;
    arg.mId = mType;
    arg.mPath = path;
    arg.mResultPath = &mFilePath;

    auto* io_mgr = detail::FileIOMgr::instance();
    s32 handle = io_mgr->load(arg);
    if (handle < 0)
        return false;

    sead::FormatFixedSafeString<1024> command(
        "File = %s, Arg = %s %%AGL_ROOT%%/tools/temporary/param_temp, WaitEnd = True, "
        "WindowStyle = Hidden",
        "%AGL_ROOT%/tools/bin/Win32/aglParameterBinaryConverter.exe", mFilePath.cstr());
    io_mgr->close(handle);

    command.format("%%AGL_ROOT%%/tools/temporary/param_temp.b%s", mType.cstr());
    arg.mPath = command;
    arg.mResultPath = nullptr;
    handle = io_mgr->load(arg);
    if (handle < 0)
        return false;

    ResParameterArchive archive(io_mgr->mFileHandles[handle].mData);
    if (dump)
        archive.getRootList().dump(0, nullptr);

    applyResParameterArchive(archive);
    return true;
}

void IParameterIO::applyResParameterArchive(ResParameterArchive arc) {
    SEAD_ASSERT(arc.isValid());
    mResFileSize = arc.ptr()->file_size;

    if (mVersion != arc.ptr()->pio_version)
        callbackInvalidVersion_(arc);

    applyResParameterList(arc.getRootList());
}

void IParameterIO::applyResParameterArchiveLerp(ResParameterArchive arc_a,
                                                ResParameterArchive arc_b, f32 t) {
    SEAD_ASSERT(arc_a.isValid());
    SEAD_ASSERT(arc_b.isValid());

    if (mVersion != arc_a.ptr()->pio_version)
        callbackInvalidVersion_(arc_a);

    if (mVersion != arc_b.ptr()->pio_version)
        callbackInvalidVersion_(arc_b);

    applyResParameterList(arc_a.getRootList(), arc_b.getRootList(), t);
}

// NON_MATCHING: the compiler orders the three property comparisons as forward branches instead
// of testing one property at a time, and materialises one global address differently.
s32 IParameterIO::listenPropertyEventIO(sead::hostio::Reflexible* reflexible,
                                        const sead::hostio::PropertyEvent* event) {
    const auto self = reinterpret_cast<const u8*>(this);
    if (event->mProperty == self) {
        if (save(sead::SafeString::cEmptyString, 0x2000000))
            return 1;
    } else if (event->mProperty == self + 1) {
        if (save(mFilePath, 0x2000000))
            return 1;
    } else if (event->mProperty == self + 2) {
        load(sead::SafeString::cEmptyString, (mFlags >> 1) & 1);
        return 2;
    }
    return 0;
}

bool IParameterIO::isCompleteArchive(ResParameterArchive archive, bool x) const {
    return isComplete(archive.getRootList(), x);
}

}  // namespace agl::utl
