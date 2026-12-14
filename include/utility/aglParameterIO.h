#pragma once

#include "KingSystem/Utils/Types.h"
#include "utility/aglParameterList.h"

namespace sead {
class XmlDocument;
}

namespace sead::hostio {
class EventDispatcher;
}

namespace agl::utl {

class IParameterIO : public IParameterList {
public:
    IParameterIO();
    IParameterIO(const sead::SafeString& name, u32 version);
    ~IParameterIO() override { ; }

    virtual bool save(const sead::SafeString& path, u32) const;
    virtual void applyResParameterArchive(ResParameterArchive arc);
    virtual void applyResParameterArchiveLerp(ResParameterArchive arc_a, ResParameterArchive arc_b,
                                              f32 t);

    bool load(const sead::SafeString& path, bool dump);
    void loadText(const void* data, u32 size, bool);

    bool isCompleteArchive(ResParameterArchive archive, bool) const;

    void genMessageIO(sead::hostio::Context* context, u32);
    s32 listenPropertyEventIO(sead::hostio::Reflexible* reflexible,
                              const sead::hostio::PropertyEvent* event);

protected:
    virtual void callbackInvalidVersion_(ResParameterArchive) {}
    void writeHeader_(sead::XmlElement* element, sead::Heap* heap) const;

    bool save_(const sead::SafeString& path, const sead::XmlDocument* document) const;

    sead::FixedSafeString<64> mType;                                        // 0x48
    u32 mVersion;                                                           // 0xa0
    sead::hostio::EventDispatcher* mpEventListener = nullptr;               // 0xa8
    sead::FixedSafeString<256> mFilePath = sead::SafeString::cEmptyString;  // 0xb0
    u32 mResFileSize = 0;                                                   // 0x1c8
    u32 mFlags;                                                             // 0x1cc
};

KSYS_CHECK_SIZE_NX150(IParameterIO, 0x1d0);

}  // namespace agl::utl
