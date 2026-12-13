#pragma once

#include "common/aglInitArg.h"

namespace sead {
class ArchiveRes;
}

namespace sead::hostio {
class Node;
}

namespace agl {

void Initialize(const InitArg& arg);
void Finalize();
void LoadResource(sead::ArchiveRes* archive_res);
void AppendRootNodeToOR(sead::hostio::Node* node);

}  // namespace agl
