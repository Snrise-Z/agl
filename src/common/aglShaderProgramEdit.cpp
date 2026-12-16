#include "common/aglShaderProgramEdit.h"

#include <heap/seadHeap.h>

#include "common/aglResShaderProgram.h"
#include "common/aglResShaderSource.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderProgramArchive.h"
#include "common/aglShaderSource.h"
#include "detail/aglRootNode.h"

namespace agl {

// NON_MATCHING: register allocation and instruction scheduling only; the shader stage loop keeps
// its counter in a single register instead of a separate sign-extended copy and the heap stays in
// a register instead of being spilled to the stack, but the same compile information, macro lists
// and macro-index buffer are built.
void ShaderProgramEdit::initialize(ShaderProgramArchive* archive, s32 program_index,
                                   ResShaderProgram res, sead::Heap* heap) {
    mArchive = archive;
    mProgramIndex = program_index;

    ShaderProgram* program = &mArchive->mShaderPrograms[mProgramIndex];

    for (s32 type = 0; type < cShaderType_Num; ++type) {
        const u16 source_index = res.ref().mSourceIndex[type];
        if (source_index == 0xffff) {
            mShaderCompileInfos[type].mShaderSource = nullptr;
            continue;
        }

        ShaderCompileInfo& compile_info = mShaderCompileInfos[type];
        compile_info.mShaderSource = &mArchive->mShaderSources[static_cast<s16>(source_index)];

        ResShaderMacroArray macros = res.getResShaderMacroArray(static_cast<ShaderType>(type));
        compile_info.create(macros.getNum(),
                            program->mVariationBuffer->mVariationBuffer.mMacros.size(), heap);

        compile_info.mName =
            ResShaderSource(compile_info.mShaderSource->mResShaderSource).getName();
        for (ResShaderMacroArray::constIterator it = macros.constBegin(),
                                                it_end = macros.constEnd();
             it != it_end; ++it) {
            ResShaderMacro macro(&*it);
            compile_info.mMacroNames.pushBack(macro.getName());
            compile_info.mMacroValues.pushBack(macro.getValue());
        }

        program->getShader(static_cast<ShaderType>(type))->mCompileInfo = &compile_info;
    }

    const s32 macro_num = program->mVariationBuffer->mVariationBuffer.mMacros.size();
    if (macro_num >= 1) {
        mMacroIndices.tryAllocBuffer(macro_num, heap);
        u32* indices = mMacroIndices.getBufferPtr();
        const s32 num = mMacroIndices.size();
        for (s32 i = 0; i < num; ++i)
            indices[i] = 0;
    }

    detail::RootNode::setNodeMeta(this, "Icon = CIRCLE_ORENGE");
}

void ShaderProgramEdit::updateRawText() {
    for (s32 type = 0; type < cShaderType_Num; ++type) {
        ShaderSource* source = mShaderCompileInfos[type].mShaderSource;
        if (!source || (source->mFlags & 1) == 0)
            continue;

        mShaderCompileInfos[type].mRawText = source->mRawText;
        mArchive->mShaderPrograms[mProgramIndex].reserveSetUpAllVariation();
    }
}

}  // namespace agl
