#include "eft/aglefStar.h"

#include <basis/seadNew.h>
#include <math/seadMathCalcCommon.h>
#include <random/seadRandom.h>
#include "common/aglGPUMemAddr.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderProgramArchive.h"
#include "detail/aglUniformBlock.h"

namespace agl::eft {

void Star::setUpShader(ShaderProgramArchive* archive, sead::Heap* heap) {
    ShaderProgram* program =
        archive->getShaderProgram(archive->searchShaderProgramIndex("star_render"));
    program->createUniformBlock(2, heap);
    program->setUniformBlockName(0, "Context");
    program->setUniformBlockName(1, "UnitInfo");
}

void Star::allocateUnit(sead::Heap* heap, u32 num_units) {
    if (num_units == 0)
        return;

    mUnits.tryAllocBuffer(static_cast<s32>(num_units), heap);

    const s32 block_num = sead::Mathf::ceil(static_cast<f32>(mUnits.size()) / mUnitsPerBlock);
    mBlocks.tryAllocBuffer(block_num, heap);

    const u32 num_blocks = mBlocks.size();
    if (num_blocks == 0)
        return;

    u32 remaining = mUnits.size();
    for (u32 i = 0; i < num_blocks; ++i) {
        UniformBlock& block = mBlocks[i];
        const u32 count = sead::Mathu::min(remaining, mUnitsPerBlock);

        // Only the first block and the last (possibly partially filled) block need their own
        // declaration; every full block reuses the layout of the first one.
        if (i == 0 || count != mUnitsPerBlock) {
            block.startDeclare(1, heap);
            block.declare_(UniformBlock::Type_Struct, static_cast<s32>(count), sizeof(Unit), 16);
        } else {
            block.declare(mBlocks[0]);
        }

        block.create(heap, 1, 1);
        remaining -= mUnitsPerBlock;
    }
}

// NON_MATCHING: identical logic; only the order in which the fields of the temporary address
// used for the CPU cache flush are loaded and stored differs.
void Star::updateUnit(f32 range_min, f32 range_max) {
    // The random number generator is only needed to randomize the units.
    {
        sead::Random random(0xa120612a);

        const u32 num_units = mUnits.size();
        for (u32 i = 0; i < num_units; ++i) {
            Unit& unit = mUnits[i];

            sead::Vector3f direction;
            do {
                direction.x = random.getF32Range(-1.0f, 1.0f);
                direction.y = random.getF32Range(-1.0f, 1.0f);
                direction.z = random.getF32Range(-1.0f, 1.0f);
            } while (direction.normalize() == 0.0f);

            unit.mDirection = direction;
            unit.mRandom0 = random.getF32();
            unit.mRandom1 = random.getF32Range(range_min, range_max);
            unit.mRandom2 = random.getF32Range(range_min, range_max);
            unit.mRandom3 = random.getF32Range(range_min, range_max);
            unit.mRandom4 = random.getF32();
        }
    }

    const u32 num_blocks = mBlocks.size();
    if (num_blocks == 0)
        return;

    u32 remaining = mUnits.size();
    for (u32 i = 0, unit_offset = 0; i < num_blocks; ++i) {
        const u32 count = sead::Mathu::min(remaining, mUnitsPerBlock);
        UniformBlock& block = mBlocks[i];

        block.dcbz(0);
        const Unit* unit = &mUnits[unit_offset];
        block.setDataStruct_(block.mGpuAddr, 0, unit, 0, count, sizeof(Unit));

        const GPUMemAddrBase addr(block.mMemAddr,
                                  block.mViewIndex * block.mViewStride * block.mStride);
        addr.flushCPUCache(block.mSize);

        remaining -= mUnitsPerBlock;
        unit_offset += mUnitsPerBlock;
    }
}

}  // namespace agl::eft
