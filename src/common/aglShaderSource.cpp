#include "common/aglShaderSource.h"

#include <cstring>

#include "common/aglResShaderSource.h"
#include "common/aglShaderProgramArchive.h"
#include "detail/aglPrivateResource.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderTextUtil.h"

namespace agl {

void ShaderSource::initialize(ShaderProgramArchive* archive, s32 index, ResShaderSource res,
                              bool is_referenced, sead::Heap* heap) {
    mArchive = archive;
    mResShaderSource = res.ptr();
    mIndex = static_cast<u16>(index);
    mFlags = is_referenced ? mFlags | 2 : mFlags & ~2u;

    mArchive->mShaderSourceNames[mIndex] = res.getName();
    mArchive->mShaderSourceTexts[mIndex] = res.getText();

    const s32 source_num = mArchive->mShaderSources.size();
    if (source_num >= 1)
        mBuffer.tryAllocBuffer(source_num, heap);
    u8* source_bytes = mBuffer.getBufferPtr();
    for (u32 i = 0, n = static_cast<u32>(mBuffer.size()); i < n; ++i)
        source_bytes[i] = 0;

    detail::RootNode::setNodeMeta(this, "Icon = NOTE");
}

// NON_MATCHING: register allocation and stack frame layout only; the local source string and the
// is_used array end up in different stack slots, so the loop that writes the used-source flags
// back is emitted in a different form, but the same expanded text is created and the same flags
// are stored.
void ShaderSource::expand() {
    if ((mFlags & 2) == 0)
        return;

    if (mRawText) {
        delete mRawText;
        mRawText = nullptr;
    }

    sead::SafeString source(mArchive->mShaderSourceTexts[mIndex]);
    bool is_used[1024];
    mRawText = detail::ShaderTextUtil::createRawText(
        source, mArchive->mShaderSourceNames.getBufferPtr(),
        mArchive->mShaderSourceTexts.getBufferPtr(), mArchive->mShaderSources.size(), is_used,
        detail::PrivateResource::instance()->getShaderHeap());

    for (s32 i = 0; i < mArchive->mShaderSources.size(); ++i)
        mArchive->mShaderSources[i].mBuffer[mIndex] = static_cast<u8>(is_used[i]);
}

}  // namespace agl
