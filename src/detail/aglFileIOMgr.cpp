#include "detail/aglFileIOMgr.h"

#include <basis/seadNew.h>
#include <filedevice/nin/seadNinHostIOFileDevice.h>
#include <filedevice/seadFileDevice.h>
#include <filedevice/seadFileDeviceMgr.h>
#include <stream/seadBufferStream.h>
#include <stream/seadFileDeviceStream.h>

#include "Game/seadXmlDocument.h"
#include "detail/aglPrivateResource.h"

namespace agl::detail {

SEAD_SINGLETON_DISPOSER_IMPL(FileIOMgr)

FileIOMgr::CreateArg::CreateArg() : mEnableCheckout(false) {}

FileIOMgr::FileIOMgr()
    : mFileDevice(nullptr), mFileHandles(), mCriticalSection(), mFlags(0),
      mCheckoutCommandPath("%AGL_ROOT%/tools/bat/perforce_save.bat") {}

FileIOMgr::~FileIOMgr() {
    mFileHandles.freeBuffer();
}

// NON_MATCHING: the handle array is cleared with an equivalent loop that has a different
// instruction ordering and register allocation.
void FileIOMgr::initialize(const FileIOMgr::CreateArg& create_arg, sead::Heap* heap) {
    if (heap) {
        mFileHandles.tryAllocBuffer(cFileHandleNum, heap, 8);
        FileHandleData* handle = mFileHandles.getBufferPtr();
        for (s32 i = mFileHandles.size(); i > 0; i--, handle++) {
            handle->mData = nullptr;
            handle->mSize = 0;
            handle->mNeedUnload = 0;
            handle->_10 = 0;
        }

        mFileDevice = new (heap, 8) sead::NinHostIOFileDevice();
        sead::FileDeviceMgr::instance()->mount(mFileDevice, "agl_hostpc");
    }

    mFlags = create_arg.mEnableCheckout ? (mFlags | cFlagEnableCheckout) :
                                          (mFlags & ~u32(cFlagEnableCheckout));
}

// NON_MATCHING: identical logic, but the empty-id test and the format string construction use an
// equivalent instruction sequence with a different ordering.
bool FileIOMgr::showDialog(sead::hostio::FileInfo* file_info, const sead::SafeString& mode,
                           const sead::SafeString& id1, const sead::SafeString& id2_or_filter,
                           const sead::SafeString& file_name) const {
    sead::FormatFixedSafeString<1024> msg(
        "FileName = %s, Mode = %s, Id = %s,Filter = "
        "%sファイル(*.%s)|*.%s|すべてのファイル(*.*)|*.*",
        file_name.cstr(), mode.cstr(),
        id1 == sead::SafeString::cEmptyString ? id2_or_filter.cstr() : id1.cstr(),
        id2_or_filter.cstr(), id2_or_filter.cstr(), id2_or_filter.cstr());
    return false;
}

inline void FileIOMgr::checkout_(const sead::SafeString& arg) const {
    const char* format = (mFlags & cFlagNormalWindowStyle) ?
                             "File = %s, Arg = %s, WaitEnd = True, WindowStyle = Normal" :
                             "File = %s, Arg = %s, WaitEnd = True, WindowStyle = Hidden";
    sead::FormatFixedSafeString<1024> msg(format, mCheckoutCommandPath.cstr(), arg.cstr());
}

inline void FileIOMgr::showErrorDialog_(const sead::SafeString& file) const {
    sead::FormatFixedSafeString<1024> msg(
        "%sの保存に失敗しました。\n保存先のアクセス権を確認して下さい。", file.cstr());
}

// NON_MATCHING: identical logic, but the stack frame layout and the checkout string construction
// differ in instruction ordering.
bool FileIOMgr::save(const sead::XmlDocument& document, const FileIOMgr::DialogArg& dialog_arg,
                     u32 buffer_size) {
    mCriticalSection.lock();

    sead::SafeString path = sead::SafeString::cEmptyString;
    if (dialog_arg.mPath == sead::SafeString::cEmptyString) {
        const char* mode = (mFlags & cFlagEnableCheckout) ? "SaveAcceptReadOnlyFile" : "Save";
        // NOTE: sead::hostio::FileInfo is not modelled; the dialog only ever reads its path.
        if (!showDialog(reinterpret_cast<sead::hostio::FileInfo*>(&path), mode, dialog_arg.mId,
                        dialog_arg, dialog_arg.mFileName)) {
            mCriticalSection.unlock();
            return false;
        }
    } else {
        path = dialog_arg.mPath;
    }

    if (!dialog_arg.mNoCheckout && (mFlags & cFlagEnableCheckout))
        checkout_(path);

    bool result = false;
    {
        sead::FileHandle file_handle;
        sead::FileDevice* device =
            mFileDevice->tryOpen(&file_handle, path, sead::FileDevice::cFileOpenFlag_WriteOnly, 0);
        if (!device) {
            showErrorDialog_(path);
        } else {
            sead::Heap* heap = PrivateResource::instance()->getDebugHeap();
            u8* buffer = new (heap, 0x40) u8[buffer_size];
            sead::FileDeviceWriteStream write_stream(&file_handle, sead::Stream::Modes::Binary);
            sead::BufferWriteStream buffer_stream(&write_stream, buffer, buffer_size);
            document.save(&buffer_stream, heap, false, nullptr);
            buffer_stream.flush();
            device->tryClose(&file_handle);

            if (dialog_arg.mResultPath)
                dialog_arg.mResultPath->copy(path);

            delete[] buffer;
            result = true;
        }
    }

    mCriticalSection.unlock();
    return result;
}

// NON_MATCHING: identical logic, but the free-handle search and the result copy use an equivalent
// instruction sequence with a different stack frame.
s32 FileIOMgr::load(const FileIOMgr::DialogArg& dialog_arg) {
    mCriticalSection.lock();

    s32 handle_index = -1;
    FileHandleData* handle = nullptr;
    if (mFileHandles.size() != 0) {
        handle = mFileHandles.getBufferPtr();
        handle_index = 0;
        for (;;) {
            if (handle->mData == nullptr)
                break;

            handle_index++;
            handle++;
            if (handle_index == mFileHandles.size()) {
                handle = nullptr;
                handle_index = -1;
                break;
            }
        }
    }

    sead::SafeString path = sead::SafeString::cEmptyString;
    if (dialog_arg.mPath == sead::SafeString::cEmptyString) {
        // NOTE: sead::hostio::FileInfo is not modelled; the dialog only ever reads its path.
        if (!showDialog(reinterpret_cast<sead::hostio::FileInfo*>(&path), "Open", dialog_arg.mId,
                        dialog_arg, dialog_arg.mFileName)) {
            mCriticalSection.unlock();
            return -1;
        }
    } else {
        path = dialog_arg.mPath;
    }

    sead::FileDevice::LoadArg load_arg;
    load_arg.path = path;
    load_arg.heap = PrivateResource::instance()->getDebugHeap();
    load_arg.alignment = dialog_arg.mAlignment;

    handle->mData = mFileDevice->tryLoad(load_arg);
    if (handle->mData) {
        handle->mSize = load_arg.read_size;

        if (dialog_arg.mResultPath)
            dialog_arg.mResultPath->copy(path);

        handle->mNeedUnload = dialog_arg.mNeedUnload;
    } else {
        handle_index = -1;
    }

    mCriticalSection.unlock();
    return handle_index;
}

void FileIOMgr::close(s32 handle_index) {
    mCriticalSection.lock();

    FileHandleData& handle = mFileHandles[handle_index];
    if (handle.mData) {
        delete[] handle.mData;
        handle.mData = nullptr;
        handle.mSize = 0;
        handle._10 = 0;
    }

    mCriticalSection.unlock();
}

}  // namespace agl::detail
