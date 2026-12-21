#pragma once

#include <container/seadBuffer.h>
#include <prim/seadNamable.h>
#include <prim/seadSafeString.h>
#include "common/aglAttributeLocation.h"
#include "common/aglDisplayList.h"
#include "common/aglImageLocation.h"
#include "common/aglResBinaryShaderProgram.h"
#include "common/aglResShaderProgram.h"
#include "common/aglResShaderSymbol.h"
#include "common/aglSamplerLocation.h"
#include "common/aglShader.h"
#include "common/aglShaderEnum.h"
#include "common/aglShaderLocation.h"
#include "common/aglShaderStorageBlockLocation.h"
#include "common/aglUniformLocation.h"

namespace sead {
class Heap;
}

namespace agl {

class DrawContext;
class ShaderProgramEdit;
class ShaderStorageBlock;

namespace pfx {
class AutoExposure;
}

class ShaderProgram {
public:
    class VariationBuffer {
    public:
        // A macro that selects one of the precompiled program variations. The values are the
        // variation IDs from the resource and mVariationNum is the number of programs generated
        // for this macro.
        struct Macro {
            sead::SafeString mName;                  // 0x00
            sead::SafeString mID;                    // 0x10
            sead::Buffer<sead::SafeString> mValues;  // 0x20
            u16 mVariationNum;                       // 0x30
            u16 _32;                                 // 0x32
            u32 _34;                                 // 0x34
        };
#ifdef SWITCH
        static_assert(sizeof(Macro) == 0x38,
                      "agl::ShaderProgram::VariationBuffer::Macro size mismatch");
#endif

        virtual ~VariationBuffer();

        void initialize(s32, sead::Heap*);
        void createMacro(s32, const sead::SafeString&, const sead::SafeString&, s32, sead::Heap*);
        void setMacroValue(s32, s32, const sead::SafeString&);
        void create(sead::Heap*);
        s32 searchShaderProgramIndex(s32, const char* const*, const char* const*, s32) const;

        friend class ShaderProgram;
        friend class ShaderProgramArchive;
        friend class ShaderProgramEdit;

        s32 getVariationNum() const { return mVariations.getSize(); }
        ShaderProgram* getVariation(s32 index) { return &mVariations.getBufferPtr()[index]; }

    private:
        ShaderProgram* mProgram;                               // 0x08
        sead::Buffer<ShaderProgram> mVariations;               // 0x10
        sead::Buffer<Macro> mMacros;                           // 0x20
        ShaderProgramEdit* mShaderProgramEdit;                 // 0x30
        u32 mNumShaderTypes;                                   // 0x38
        const ResShaderVariationArrayData* mVariationDefault;  // 0x40
        const ResShaderSymbolArrayData* mUniformBlockSymbols;  // 0x48
        u32 mRegisterUniformBlockIndex;                        // 0x50
        void* mUnused;                                         // 0x58
    };

    // The variation buffer and the name it is registered under are allocated together.
    struct VariationBufferHolder {
        sead::SafeString mName;            // 0x00
        VariationBuffer mVariationBuffer;  // 0x10
    };
#ifdef SWITCH
    static_assert(sizeof(VariationBuffer) == 0x60, "agl::ShaderProgram::VariationBuffer size");
    static_assert(sizeof(VariationBufferHolder) == 0x70,
                  "agl::ShaderProgram::VariationBufferHolder size");
#endif

    ShaderProgram();

    virtual ~ShaderProgram();

    void cleanUp();
    void destroyLocationBuffers();
    void initializeVariation(const sead::SafeString&, s32, sead::Heap*);
    void createVariationMacro(s32, const sead::SafeString&, const sead::SafeString&, s32,
                              sead::Heap*);
    void setVariationMacroValue(s32, s32, const sead::SafeString&);
    void createVariation(sead::Heap*);
    bool hasStage(ShaderType) const;
    const Shader& getShader(ShaderType) const;
    Shader* getShader(ShaderType);

    void initialize_(const sead::SafeString&, ResShaderVariationArray, sead::Heap*);
    void initialize(ResShaderProgram, sead::Heap*);
    void initialize(ResBinaryShaderProgram, sead::Heap*);

    void createAttribute(s32, sead::Heap*);
    void setAttributeName(s32, const sead::SafeString&);
    void createUniform(s32, sead::Heap*);
    void setUniformName(s32, const sead::SafeString&);
    void destroyUniform();
    void createSamplerLocation(s32, sead::Heap*);
    void setSamplerLocationName(s32, const sead::SafeString&);
    void destroySamplerLocation();
    void createImageLocation(s32, sead::Heap*);
    void setImageLocationName(s32, const sead::SafeString&);
    void createUniformBlock(s32, sead::Heap*);
    void setUniformBlockName(s32, const sead::SafeString&);
    void createShaderStorageBlock(s32, sead::Heap*);
    void setShaderStorageBlockName(s32, const sead::SafeString&);

    void activate(DrawContext*, bool) const;
    bool validate_() const;
    s32 setUpAllVariation(bool);
    void reserveSetUpAllVariation();
    void dispatchCompute(DrawContext*, s32, s32, s32) const;
    void dispatchComputeIndirect(DrawContext*, const ShaderStorageBlock&, s32, s64) const;

    UniformLocation* getUniform(s32 index) const { return &mUniformLocations[index]; }

    /// The location a uniform block of the program is bound to.
    const UniformBlockLocation& getUniformBlockLocation(s32 index) const {
        return mUniformBlockLocations[index];
    }
    /// The location a sampler of the program reads its texture from.
    const SamplerLocation& getSamplerLocation(s32 index) const { return mSamplerLocations[index]; }
    /// The location an image of the program is bound to.
    const ImageLocation& getImageLocation(s32 index) const { return mImageLocations[index]; }
    /// The location a shader storage block of the program is bound to.
    const ShaderStorageBlockLocation& getShaderStorageBlockLocation(s32 index) const {
        return mShaderStorageBlockLocations[index];
    }
    /// The uniform blocks of the program's resource, each with the uniforms it declares.
    const ResShaderSymbolArrayData* getUniformBlockSymbols() const {
        return mVariationBuffer->mVariationBuffer.mUniformBlockSymbols;
    }

    /// The macros that select the variation of the program. The variation index is the sum of the
    /// value index chosen for every macro multiplied by the macro's mVariationNum stride.
    const sead::Buffer<VariationBuffer::Macro>& getVariationMacros() const {
        return mVariationBuffer->mVariationBuffer.mMacros;
    }

    /// Returns the program of a variation; variation 0 is the base program itself.
    ShaderProgram* getVariation(s32 index) const {
        if (index <= 0)
            return mVariationBuffer->mVariationBuffer.mProgram;
        return &mVariationBuffer->mVariationBuffer.mVariations[index - 1];
    }

    /// Returns the program of the variation whose macros with the given names have the given
    /// values. The macros that are not named keep the value this program has for them.
    ShaderProgram* getVariation(s32 num_names, const char* const* names,
                                const char* const* values) {
        return getVariation(mVariationBuffer->mVariationBuffer.searchShaderProgramIndex(
            num_names, names, values, mVariationIndex));
    }

private:
    friend class ShaderProgramArchive;
    friend class ShaderProgramEdit;
    friend class pfx::AutoExposure;

    void setUpForVariation_() const;
    bool forceValidate_(bool) const;
    void updateLocation() const;

    VariationBufferHolder* mVariationBuffer;                                        // 0x08
    mutable u8 mFlags;                                                              // 0x10
    u8 _11[1];                                                                      // 0x11
    u16 mVariationIndex;                                                            // 0x12
    u8 _14[4];                                                                      // 0x14
    DisplayList mShaderDisplayList;                                                 // 0x18
    mutable sead::Buffer<AttributeLocation> mAttributeLocations;                    // 0x278
    mutable sead::Buffer<UniformLocation> mUniformLocations;                        // 0x288
    mutable sead::Buffer<UniformBlockLocation> mUniformBlockLocations;              // 0x298
    mutable sead::Buffer<ShaderStorageBlockLocation> mShaderStorageBlockLocations;  // 0x2a8
    mutable sead::Buffer<SamplerLocation> mSamplerLocations;                        // 0x2b8
    mutable sead::Buffer<ImageLocation> mImageLocations;                            // 0x2c8
    VertexShader mVertexShader;                                                     // 0x2d8
    FragmentShader mFragmentShader;                                                 // 0x2f8
    GeometryShader mGeometryShader;                                                 // 0x318
    ComputeShader mComputeShader;                                                   // 0x338
    mutable NVNprogram mNVNprogram;                                                 // 0x358
    void* mNVNprogramPtr;                                                           // 0x418
    mutable u16 mNVNprogramFlag;                                                    // 0x420
};
#ifdef SWITCH
static_assert(sizeof(ShaderProgram) == 0x428, "agl::ShaderProgram size mismatch");
#endif

}  // namespace agl
