#pragma once

#include <basis/seadTypes.h>
#include <prim/seadSafeString.h>

namespace sead {
class Heap;
}

namespace agl::detail {

// Expands the `#include` directives of a shader source text against the archive's source table.
class ShaderTextUtil {
public:
    static sead::HeapSafeString* createRawText(const sead::SafeStringBase<char>& source,
                                               const char* const* source_names,
                                               const char* const* source_texts, s32 source_num,
                                               bool* is_used, sead::Heap* heap);
};

}  // namespace agl::detail
