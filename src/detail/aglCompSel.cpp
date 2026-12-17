#include "detail/aglCompSel.h"

#include "common/aglTextureFormatInfo.h"

namespace agl::detail {

CompSel::CompSel() : mCompSel0(2), mCompSel1(3), mCompSel2(4), mCompSel3(5) {}

void CompSel::setDefault(TextureFormat format) {
    mCompSel0 = TextureFormatInfo::getDefaultCompSel(format, 0);
    mCompSel1 = TextureFormatInfo::getDefaultCompSel(format, 1);
    mCompSel2 = TextureFormatInfo::getDefaultCompSel(format, 2);
    mCompSel3 = TextureFormatInfo::getDefaultCompSel(format, 3);
}

}  // namespace agl::detail
