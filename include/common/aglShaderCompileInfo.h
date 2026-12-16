#pragma once

#include <container/seadPtrArray.h>
#include <hostio/seadHostIONode.h>
#include "common/aglShader.h"
#include "common/aglShaderEnum.h"

namespace sead {
class Heap;
}

// more information:
// https://github.com/aboood40091/sead/blob/master/packages/agl/include/common/aglShaderCompileInfo.h
namespace agl {

class ShaderProgram;
class ShaderProgramEdit;
class ShaderSource;

class ShaderCompileInfo : public sead::hostio::Node {
    friend class ShaderProgram;

public:
    static const sead::SafeString& getRegitserUniformBlockName();  // "RegisterUBO"

private:
    friend class ShaderProgramEdit;
    // this value is used as an index to a table of version lists
    // on SMO 1.2.0, located at 0x7101E80B30
    using Target = s32;

    ShaderCompileInfo();

    virtual ~ShaderCompileInfo();

    void destroy();
    void create(s32 numMacros, s32 numVariations, sead::Heap*);
    void clearVariation();
    void pushBackVariation(const char*, const char*);
    void calcCompileSource(ShaderType, sead::BufferedSafeString*, Target, bool);

private:
    sead::SafeString mName = "unititled";         // 0x08
    sead::HeapSafeString* mRawText = nullptr;     // 0x18
    void* _20 = nullptr;                          // 0x20
    sead::PtrArray<const char> mMacroNames;       // 0x28
    sead::PtrArray<const char> mMacroValues;      // 0x38
    sead::PtrArray<const char> mVariationNames;   // 0x48
    sead::PtrArray<const char> mVariationValues;  // 0x58
    ShaderSource* mShaderSource;                  // 0x68
};
#ifdef SWITCH
static_assert(sizeof(ShaderCompileInfo) == 0x70, "agl::ShaderCompileInfo size mismatch");
#endif

}  // namespace agl
