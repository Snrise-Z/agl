#pragma once

#include <container/seadBuffer.h>
#include <filedevice/nin/seadNinHostIOFileDevice.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include <thread/seadCriticalSection.h>

namespace sead {
namespace hostio {
class FileInfo;
}
class Heap;
class FileDevice;
class NinHostIOFileDevice;
class XmlDocument;
class XmlElement;
}  // namespace sead

namespace agl::utl {
class IParameterIO;
class ScreenShotMgr;
}  // namespace agl::utl

namespace agl::detail {

class FileIOMgr : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(FileIOMgr)
    friend class agl::utl::IParameterIO;
    friend class agl::utl::ScreenShotMgr;

public:
    enum Flag {
        cFlagEnableCheckout = 1 << 0,
        cFlagNormalWindowStyle = 1 << 1,
    };

    class CreateArg {
    public:
        CreateArg();

        bool mEnableCheckout;  // 0x0
    };

    class DialogArg : public sead::SafeString {
    public:
        DialogArg();

        sead::SafeString mFileName;             // 0x10
        sead::SafeString mId;                   // 0x20
        sead::SafeString mPath;                 // 0x30
        sead::BufferedSafeString* mResultPath;  // 0x40
        u32 mAlignment;                         // 0x48
        bool mNoCheckout;                       // 0x4c
        u32 mNeedUnload;                        // 0x50
    };

    FileIOMgr();
    virtual ~FileIOMgr();

    void initialize(const FileIOMgr::CreateArg& create_arg, sead::Heap* heap);
    void setCheckoutCommandPath(const sead::SafeString& path) { mCheckoutCommandPath = path; }
    sead::FileDevice* getFileDevice() const { return mFileDevice; }
    bool save(const sead::XmlDocument& document, const FileIOMgr::DialogArg& dialog_arg,
              u32 buffer_size);
    bool showDialog(sead::hostio::FileInfo* file_info, const sead::SafeString& mode,
                    const sead::SafeString& id1, const sead::SafeString& id2_or_filter,
                    const sead::SafeString& file_name) const;
    void checkout_(const sead::SafeString& arg) const;
    void showErrorDialog_(const sead::SafeString& file) const;
    void save(const void* data, u32 size, const FileIOMgr::DialogArg& dialog_arg);
    s32 load(const FileIOMgr::DialogArg& dialog_arg);
    void close(s32 handle_index);
    void genMessage(sead::hostio::Context* unused);
    void listenPropertyEvent(const sead::hostio::PropertyEvent* unused);

private:
    static const s32 cFileHandleNum = 0x1000;

    class FileHandleData {
    public:
        u8* mData;       // 0x00
        u32 mSize;       // 0x08
        u64 _10;         // 0x10
        u8 mNeedUnload;  // 0x18
    };

    sead::NinHostIOFileDevice* mFileDevice;           // 0x28
    sead::Buffer<FileHandleData> mFileHandles;        // 0x30
    sead::CriticalSection mCriticalSection;           // 0x40
    u32 mFlags;                                       // 0x80
    sead::FixedSafeString<256> mCheckoutCommandPath;  // 0x88
};

static_assert(sizeof(FileIOMgr) == 0x1a0);

/// Normalizes the directory delimiters of \a path and strips redundant components. The result is
/// written to \a out.
void NormalizePath(sead::BufferedSafeStringBase<char>* out, const sead::SafeStringBase<char>& path,
                   char delimiter, bool flag);
/// Replaces every directory delimiter of \a path with \a delimiter.
void ReplaceDirectoryDelimiter(sead::BufferedSafeStringBase<char>* path, char delimiter, bool flag);

/// Reads the whole file \a path into a heap-allocated buffer.
bool LoadFile(void** data, u32* size, sead::Heap* heap, int alignment,
              const sead::SafeStringBase<char>& path, int flag);
/// Serializes \a document and writes it to \a path.
void WriteXML(sead::Heap* heap, const sead::SafeStringBase<char>& path, sead::XmlDocument* document,
              const void* data, u32 size, u32 alignment, bool flag);
/// Returns the offset of the binary part inside the ftxb \a data, skipping its XML part.
u32 CheckXMLBinaryPartOffset(const u8* data, u32 size);

/// Removes \a element and its children from the XML tree and frees it.
void DeleteXmlNodeRecursive(sead::XmlElement* element);

}  // namespace agl::detail
