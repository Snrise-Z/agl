#include "g3d/aglShaderUtilG3D.h"

#include <nn/gfx/gfx_Buffer.h>
#include <nvn/nvn_FuncPtrInline.h>

#include "common/aglDrawContext.h"
#include "common/aglShaderEnum.h"
#include "common/aglShaderLocation.h"
#include "driver/aglNVNMgr.h"

namespace agl::g3d {

void ShaderUtilG3D::load(DrawContext* draw_context, const ShaderLocation& location,
                         const nn::gfx::TBuffer<nn::gfx::ApiVariationNvn8>& buffer, u64 size, s32) {
    if (size == 0)
        return;

    const NVNbufferAddress address =
        nvnBufferGetAddress(static_cast<NVNbuffer*>(buffer.ToData()->pNvnBuffer));
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;

    for (s32 i = 0; i < cShaderType_Num; ++i) {
        const ShaderType shader_type = static_cast<ShaderType>(i);
        if (location.getLocation(shader_type) == -1)
            continue;

        nvnCommandBufferBindUniformBuffer(
            command_buffer, driver::NVNMgr::getNVNshaderStage(shader_type),
            location.getLocation(shader_type), address, static_cast<u32>(size));
    }
}

}  // namespace agl::g3d
