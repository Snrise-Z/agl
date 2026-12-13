#pragma once

#include "environment/aglEnvObjBuffer.h"

namespace agl::env {

// TODO
class EnvObjMgr : public EnvObjBuffer {
public:
    class InitArg : public EnvObjBuffer::AllocateArg {
    public:
        InitArg();

    private:
        u32 _20c = 0x100;
        u32 _210 = 1;
    };

    // Marks the list of enabled objects as needing a rebuild, which update() performs.
    void markActiveListDirty() { mActiveListDirty |= 1; }

private:
    // TODO: the base classes (INamedObjMgr, IParameterIO) and the members in between have not
    // been decompiled yet.
    u8 _38[0x228];         // 0x038
    u32 mActiveListDirty;  // 0x260, bit 0: the list of enabled objects must be rebuilt
};

}  // namespace agl::env
