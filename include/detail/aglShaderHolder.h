#pragma once

#include <container/seadPtrArray.h>
#include <heap/seadDisposer.h>
#include <hostio/seadHostIONode.h>
#include <prim/seadSafeString.h>
#include <resource/seadArchiveRes.h>
#include "common/aglShaderProgramArchive.h"

namespace agl {

class ShaderProgram;

namespace detail {

class ShaderHolder : public sead::hostio::Node {
    SEAD_SINGLETON_DISPOSER(ShaderHolder);

public:
    ShaderHolder();
    virtual ~ShaderHolder();

    void initialize(sead::ArchiveRes* archiveRes, sead::Heap* heap);
    void setArchiveOptions(bool options) { mArchiveOptions = options; }
    ShaderProgram* getShaderProgram(s32 index) const { return mShaderPrograms[index]; }
    sead::FormatFixedSafeString<1024> genMessage(sead::hostio::Context* context);
    void listenPropertyEvent(const sead::hostio::PropertyEvent* property_event);

private:
    sead::FixedPtrArray<ShaderProgram, 200> mShaderPrograms;
    sead::UnsafeArray<ShaderProgramArchive, 6> mShaderProgramArchives;
    bool mArchiveOptions;
};
static_assert(sizeof(ShaderHolder) == 0xB00);

}  // namespace detail
}  // namespace agl
