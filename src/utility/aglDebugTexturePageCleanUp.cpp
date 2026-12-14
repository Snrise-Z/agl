#include "KingSystem/Graphics/aglDebugTexturePage.h"

// Kept in a separate translation unit so that the weakly emitted inline DebugTexturePage
// destructor calls cleanUp instead of inlining it, as in the original library.
namespace agl::utl {

void DebugTexturePage::cleanUp() {}

}  // namespace agl::utl
