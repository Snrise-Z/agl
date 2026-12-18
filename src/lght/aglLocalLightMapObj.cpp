#include "lght/aglLocalLightMapObj.h"

#include <nvn/nvn_FuncPtrInline.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglIndexStream.h"
#include "KingSystem/Graphics/aglLightMapMgr.h"
#include "common/aglDrawContext.h"
#include "common/aglShaderProgram.h"
#include "detail/aglRootNode.h"
#include "detail/aglShaderHolder.h"
#include "detail/aglUniformBlock.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglVertexAttributeHolder.h"

namespace agl::lght {

// The local light maps are rendered into floating point colour targets. The original reads the
// format from memory, so it is a plain global rather than a constant.
TextureFormat localLightMapFormat = TextureFormat::cTextureFormat_R11_G11_B10_float;

LocalLightMapObj::CreateArg::CreateArg() : mLightMapSize(0x20), mMipLevelNum(0) {}

LocalLightMapObj::LocalLightMapObj() {
    mName.format("local_lightmap_%p", this);
    // Runs the string's termination pass so the hostio name is ready for display.
    mName.cstr();
    detail::RootNode::setNodeMeta(this, "Icon=LIGHT");
}

LocalLightMapObj::~LocalLightMapObj() {
    destroyBuffer();
}

void LocalLightMapObj::destroyBuffer() {
    if (mLightMapMemAddr.isValid()) {
        mLightMapMemAddr.deleteGPUMemBlock();
        mLightMapMemAddr.invalidate();
    }

    if (mSHMemAddr.isValid()) {
        mSHMemAddr.deleteGPUMemBlock();
        mSHMemAddr.invalidate();
    }

    mLightMapInfo.freeBuffer();
    mRenderBuffer.freeBuffer();
}

void LocalLightMapObj::initialize(const CreateArg& arg, sead::Heap* heap) {
    mMipLevelNum = arg.mMipLevelNum;

    // The two light map parameters of the model and the light map entries themselves.
    mLightMapInfo.tryAllocBuffer(2, heap);

    // One render buffer with a color render target per cube map face.
    mRenderBuffer.tryAllocBuffer(1, heap);

    initializeTexture_(arg.mLightMapSize, 1, heap);

    // The scalar light map parameters: the intensity and the mip level of each of the two light
    // maps the model uses and the value the spherical harmonics data is scaled with. The original
    // declares the scalar elements with the scalar type this header names Type_Bool.
    mBlock0.startDeclare(3, heap);
    mBlock0.declare_(UniformBlock::Type_Bool, 2, 0, 1);
    mBlock0.declare_(UniformBlock::Type_Bool, 2, 0, 1);
    mBlock0.declare_(UniformBlock::Type_Bool, 1, 0, 1);
    mBlock0.create(heap, 2, 1);

    mBlock1.startDeclare(1, heap);
    mBlock1.declare_(UniformBlock::Type_Vec4, SHUtil::kSHVec4Num, 0, 1);
    mBlock1.create(heap, 2, 1);
}

// NON_MATCHING: identical logic; the register allocation, the placement of the address temporaries
// on the stack and the scheduling of the memory block setup (the alignment load and the vtable
// store around the allocation) differ from the original, which also makes the frame larger.
void LocalLightMapObj::initializeTexture_(u32 size, s32 cube_map, sead::Heap* heap) {
    // The light map has one mip level for every mip level of the light probe data plus the two
    // levels the filtering reads.
    const u32 mip_level_num = mMipLevelNum + 2;

    if (cube_map >= 2)
        mTextureData.initializeCubeMapArray(localLightMapFormat, size, size, cube_map,
                                            mip_level_num, TextureAttribute());
    else
        mTextureData.initialize_(TextureType::cTextureType_CubeMap_Array, localLightMapFormat, size,
                                 size, 6, mip_level_num, TextureAttribute(), MultiSampleType(),
                                 true);

    const u32 storage_size = mTextureData.mSurface.mStorageSize;
    if (storage_size != 0) {
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(storage_size, heap, mTextureData.mSurface.mAlignment,
                            MemoryAttribute::Default);
        mLightMapMemAddr = GPUMemAddrBase(*block, 0);
    }

    const u32 mip_size = mTextureData.mSurface.mMipSize;
    if (mip_size != 0) {
        GPUMemBlock<u8>* block = new (heap, 8) GPUMemBlock<u8>;
        block->allocBuffer_(mip_size, heap, mTextureData.mSurface.mAlignment,
                            MemoryAttribute::Default);
        mSHMemAddr = GPUMemAddrBase(*block, 0);
    }

    mTextureData.setImagePtr(mLightMapMemAddr.getVoidAddr(), 0);
    if (mSHMemAddr.isValid())
        mTextureData.setMipPtr(mSHMemAddr.getVoidAddr());

    mTextureData.flushCPUCache();
    mTextureData.setMipLevelNum_(mip_level_num, true);

    for (RenderBufferSet& set : mRenderBuffer) {
        for (s32 face = 0; face < 6; face++) {
            RenderTargetColor& target = set.mRenderTargetColor[face];
            target.setArraySlice(face);
            target.applyTextureData(mTextureData);
            target.setMipLevel(0);
            set.mRenderBuffer.setRenderTargetColor(face, &target);
        }
    }

    mTextureSampler.mSamplerObject.mMagFilter = 1;
    mTextureSampler.mSamplerObject.mMinFilter = 1;
    mTextureSampler.mSamplerObject.mMipFilter = 2;
    mTextureSampler.setDirtyFlag(4);
    mTextureSampler.applyTextureData(mTextureData);
}

bool LocalLightMapObj::setLightMapInfo(s32 index, s32 light_map_index, s32 mip_level,
                                       f32 intensity) {
    const LightMapInfo& info = mLightMapInfo[index];
    if (info.mLightMapIndex != light_map_index || info.mMipLevel != mip_level ||
        info.mIntensity != intensity) {
        mLightMapInfo[index].mLightMapIndex = static_cast<s8>(light_map_index);
        mLightMapInfo[index].mMipLevel = static_cast<s8>(mip_level);
        mLightMapInfo[index].mIntensity = intensity;
        return true;
    }

    return false;
}

bool LocalLightMapObj::setSHInfo(s32 index, s32 value, f32 intensity) {
    if (index != 0)
        return false;

    if (mSHInfoIndex != value || mSHInfoValue != intensity) {
        mSHInfoIndex = static_cast<s8>(value);
        mSHInfoValue = intensity;
        return true;
    }

    return false;
}

bool LocalLightMapObj::setSHFloatArray(s32 index, const f32* values, u32 num) {
    if (index != 0)
        return false;

    SHUtil::copy(&mSH.mCoeffs, values, num);
    return true;
}

void LocalLightMapObj::setBufferIndex(s32 buffer_index) {
    const u8 index = static_cast<u8>(buffer_index);

    mBlock0.mViewIndex = index;
    const GPUMemAddrBase addr0(mBlock0.mMemAddr, mBlock0.mViewStride * index * mBlock0.mStride);
    mBlock0.mGpuAddr = addr0.getAlignmentAddress();

    mBlock1.mViewIndex = index;
    const GPUMemAddrBase addr1(mBlock1.mMemAddr, mBlock1.mViewStride * index * mBlock1.mStride);
    mBlock1.mGpuAddr = addr1.getAlignmentAddress();
}

// NON_MATCHING: identical logic; the compiler stores the zero intensity before the branch instead
// of in both branches, spills the mip level instead of keeping it in a register across the first
// upload, and assigns the address temporaries to different stack slots than the original, so the
// instruction schedule and the frame size differ.
void LocalLightMapObj::updateGPU() const {
    mBlock0.dcbz(0);

    // The light map the object is assigned to and the mip level it is rendered with, one entry per
    // light map parameter.
    const u32 light_map_info_num = static_cast<u32>(mLightMapInfo.size());
    for (u32 i = 0; i != light_map_info_num; i++) {
        const LightMapInfo& info = mLightMapInfo[i];

        const f32 mip_level = static_cast<f32>(info.mMipLevel);
        f32 intensity = 0.0f;
        if (info.mLightMapIndex >= 0)
            intensity = info.mIntensity;

        mBlock0.setData_(mBlock0.mGpuAddr, 0, &intensity, i, 1);
        mBlock0.setData_(mBlock0.mGpuAddr, 1, &mip_level, i, 1);
    }

    const f32 sh_info = mSHInfoValue;
    mBlock0.setData_(mBlock0.mGpuAddr, 2, &sh_info, 0, 1);

    const GPUMemAddrBase addr0(mBlock0.mMemAddr,
                               mBlock0.mViewStride * mBlock0.mViewIndex * mBlock0.mStride);
    addr0.flushCPUCache(mBlock0.mSize);

    const u32 sh_vec4_num = SHUtil::getSHVec4ArraySize(mSH);
    sead::SafeArray<sead::Vector4f, SHUtil::kSHVec4Num> sh_vec4_array;
    SHUtil::getSHVec4Array(sh_vec4_array.getBufferPtr(), sh_vec4_num, mSH, mSHColor);

    mBlock1.dcbz(0);
    for (u32 i = 0; i < sh_vec4_num; i++)
        mBlock1.setData_(mBlock1.mGpuAddr, 0, &sh_vec4_array[i], static_cast<s32>(i), 1);

    const GPUMemAddrBase addr1(mBlock1.mMemAddr,
                               mBlock1.mViewStride * mBlock1.mViewIndex * mBlock1.mStride);
    addr1.flushCPUCache(mBlock1.mSize);
}

void LocalLightMapObj::applyGraphicsContext(agl::DrawContext* draw_context) {
    sead::GraphicsContext context;
    context.setDepthTestEnable(false);
    context.setDepthWriteEnable(false);
    context.setBlendEnableMask(0);
    context.setColorMask(0xffffff);
    context.apply(draw_context);
}

namespace {

// The "local_lightmap" shader of the light technique archive.
constexpr s32 cLocalLightMapProgramIndex = 87;

}  // namespace

// NON_MATCHING: the logic, the order of the calls and the GPU state are identical; only the code
// generation differs. The SH check is converted to a boolean where the original branches on it,
// the variation macro strides are combined with conditional selections where the original masks
// them, the light map count loop walks a pointer instead of an index, and the values the two
// passes share (the address of the manager's texture sampler, the addresses of the uniform block
// buffers and the variation buffer of the shader) are kept live differently, which makes the
// function 96 bytes shorter than the original.
void LocalLightMapObj::draw(agl::DrawContext* draw_context, const LightMapMgr& light_map_mgr,
                            [[maybe_unused]] s32 view_index) const {
    RenderBufferSet& buffer_set = mRenderBuffer[0];

    // The spherical harmonics data is only rendered when the object is assigned a SH entry that is
    // rendered with a non-zero intensity.
    const bool has_sh_info = mSHInfoIndex >= 0 && mSHInfoValue > 0.0f;

    // The number of light maps the object renders.
    const s32 light_map_info_num = mLightMapInfo.size();
    s32 light_map_num = 0;
    for (s32 i = 0; i != light_map_info_num; i++) {
        const LightMapInfo& info = mLightMapInfo(i);
        light_map_num += info.mLightMapIndex >= 0 && info.mIntensity > 0.0f;
    }

    // A light map slot is rendered as a cube map array when its light map holds more than one cube
    // map, i.e. more than six slices. An unused slot is rendered as one as well.
    const auto is_cube_map_array = [&](s32 index) {
        const LightMapInfo& info = mLightMapInfo[index];
        if (info.mLightMapIndex < 0)
            return true;

        const TextureData& texture_data =
            light_map_mgr.mLightMaps[info.mLightMapIndex].mTextureData;
        if (texture_data.mSurface.mTextureType !=
            static_cast<u16>(TextureType::cTextureType_CubeMap_Array))
            return false;

        const u32 slice_num = static_cast<u32>(sead::Mathi::max(
            texture_data.getMinSlice_(), static_cast<s32>(texture_data.mSurface.mDepth)));
        return slice_num > 6;
    };
    const bool cube_map_array0 = is_cube_map_array(0);
    const bool cube_map_array1 = is_cube_map_array(1);

    // The shader has one variation for every combination of the number of light maps, of whether
    // each light map slot is a cube map array and of whether the spherical harmonics are sampled.
    // Every macro contributes its stride to the variation index.
    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cLocalLightMapProgramIndex);
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& macros =
        program->getVariationMacros();
    program = program->getVariation(
        macros[0].mVariationNum * light_map_num + macros[1].mVariationNum * cube_map_array0 +
        macros[2].mVariationNum * cube_map_array1 + macros[3].mVariationNum * has_sh_info);

    // Binds the shader, its uniform blocks and the light map texture of the manager.
    const auto activate_shader = [&](ShaderProgram* shader) {
        shader->activate(draw_context, true);

        // The GPU address of the view the blocks are bound to is passed on by pointer.
        const u64 addr0 = nvnBufferGetAddress(mBlock0.getBufferObj()) +
                          mBlock0.mViewStride * mBlock0.mViewIndex * mBlock0.mStride;
        mBlock0.setUniform(draw_context, reinterpret_cast<u64>(&addr0),
                           shader->getUniformBlockLocation(0), 0, mBlock0.mSize);

        const u64 addr1 = nvnBufferGetAddress(mBlock1.getBufferObj()) +
                          mBlock1.mViewStride * mBlock1.mViewIndex * mBlock1.mStride;
        mBlock1.setUniform(draw_context, reinterpret_cast<u64>(&addr1),
                           shader->getUniformBlockLocation(1), 0, mBlock1.mSize);

        light_map_mgr.mTextureSampler.activate(draw_context, shader->getSamplerLocation(0), -1,
                                               false);
    };

    // Draws the quad triangle primitive with its vertex attribute.
    const auto draw_quad_triangle = [&]() {
        const IndexStream& index_stream = utl::PrimitiveShape::instance()->getQuadTriangleIdxStream(
            utl::PrimitiveShape::DrawType::Solid);
        if (index_stream.getNumIndices() == 0)
            return;

        NVNcommandBuffer* command_buffer =
            draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
        nvnCommandBufferDrawElements(command_buffer, index_stream.getDrawPrimitive(),
                                     static_cast<NVNindexType>(index_stream.getFormat()),
                                     index_stream.getNumIndices(),
                                     nvnBufferGetAddress(index_stream.getBufferObj()));
    };

    activate_shader(program);

    // Every active slot samples the light map it is assigned to from the sampler the shader
    // declares for that slot; location 0 is the light map texture of the manager bound above.
    for (s32 i = 0; i < mLightMapInfo.size(); i++) {
        const LightMapInfo& info = mLightMapInfo[i];
        if (info.mLightMapIndex < 0)
            continue;

        light_map_mgr.mLightMaps[info.mLightMapIndex].mTextureSampler.activate(
            draw_context, program->getSamplerLocation(i + 1), -1, false);
    }

    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);

    // The light map occupies the mip levels the object was created with; the two levels below
    // them hold the spherical harmonics data.
    const u32 light_map_mip_num = mTextureData.mSurface.mMipLevelNum - mMipLevelNum;
    for (u32 level = 0; level < light_map_mip_num; level++) {
        const f32 size = static_cast<f32>(
            sead::Mathu::max(static_cast<u32>(mTextureData.mSurface.mWidth), 1u) >> level);
        buffer_set.mRenderBuffer.setVirtualSize(sead::Vector2f(size, size));
        buffer_set.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, size, size);

        for (s32 face = 0; face < 6; face++)
            buffer_set.mRenderBuffer.getRenderTargetColor(face)->setMipLevel(level);

        buffer_set.mRenderBuffer.bind(draw_context);
        sead::Viewport viewport(buffer_set.mRenderBuffer);
        viewport.apply(draw_context, buffer_set.mRenderBuffer);

        draw_quad_triangle();

        for (s32 face = 0; face < 6; face++)
            buffer_set.mRenderBuffer.getRenderTargetColor(face)->invalidateGPUCache(draw_context);
    }

    if (mMipLevelNum == 0)
        return;

    // The spherical harmonics data is rendered into the two extra mip levels of the cube map
    // faces, at the size of mip level 2. It does not sample a light map.
    program = detail::ShaderHolder::instance()->getShaderProgram(cLocalLightMapProgramIndex);
    const sead::Buffer<ShaderProgram::VariationBuffer::Macro>& sh_macros =
        program->getVariationMacros();
    program = program->getVariation(sh_macros[1].mVariationNum + sh_macros[2].mVariationNum +
                                    sh_macros[3].mVariationNum * has_sh_info);
    activate_shader(program);
    utl::VertexAttributeHolder::instance()->getQuadTriangleAttribute().activate(draw_context);

    const f32 size =
        static_cast<f32>(sead::Mathu::max(static_cast<u32>(mTextureData.mSurface.mWidth), 1u) >> 2);
    buffer_set.mRenderBuffer.setVirtualSize(sead::Vector2f(size, size));
    buffer_set.mRenderBuffer.setPhysicalArea(0.0f, 0.0f, size, size);
    for (s32 face = 0; face < 6; face++)
        buffer_set.mRenderBuffer.getRenderTargetColor(face)->setMipLevel(2);
    buffer_set.mRenderBuffer.bind(draw_context);
    sead::Viewport viewport(buffer_set.mRenderBuffer);
    viewport.apply(draw_context, buffer_set.mRenderBuffer);
    draw_quad_triangle();
    buffer_set.mRenderBuffer.getRenderTargetColor(0)->invalidateGPUCache(draw_context);
}

bool LocalLightMapObj::updateSHDataId(s32 id) {
    if (mSHDataId == id)
        return false;

    mSHDataId = id;
    return true;
}

}  // namespace agl::lght
