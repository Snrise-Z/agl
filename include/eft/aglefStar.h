#pragma once

#include <basis/seadTypes.h>
#include <container/seadBuffer.h>
#include <hostio/seadHostIONode.h>
#include <math/seadVector.h>

namespace sead {
class Heap;
}

namespace agl {

class ShaderProgramArchive;
class UniformBlock;

namespace eft {

/// The star field, rendered with the "star_render" shader program.
class Star : public sead::hostio::Node {
public:
    /// A single star. The units are uploaded in batches in the "UnitInfo" uniform block.
    struct Unit {
        sead::Vector3f mDirection;  // 0x00 random unit vector
        f32 mRandom0;               // 0x0c random in [0, 1)
        f32 mRandom1;               // 0x10 random in [range_min, range_max)
        f32 mRandom2;               // 0x14 random in [range_min, range_max)
        f32 mRandom3;               // 0x18 random in [range_min, range_max)
        f32 mRandom4;               // 0x1c random in [0, 1)
    };
    static_assert(sizeof(Unit) == 0x20);

    /// Sets up the shader programs used to render stars.
    static void setUpShader(ShaderProgramArchive* archive, sead::Heap* heap);

    /// Allocates and initializes the star units and the uniform blocks holding them.
    void allocateUnit(sead::Heap* heap, u32 num_units);

    /// Randomizes the star positions and uploads the units to the GPU.
    void updateUnit(f32 range_min, f32 range_max);

private:
    u8 _8[0x58];                         // 0x08
    u32 mUnitsPerBlock;                  // 0x60
    sead::Buffer<Unit> mUnits;           // 0x68
    u32 _78;                             // 0x78
    sead::Buffer<UniformBlock> mBlocks;  // 0x80
    u8 _90[0x18];                        // 0x90
};
static_assert(sizeof(Star) == 0xa8);

}  // namespace eft
}  // namespace agl
