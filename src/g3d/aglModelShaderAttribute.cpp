#include "g3d/aglModelShaderAttribute.h"

#include <cstring>

#include <nn/g3d/g3d_ResMaterialData.h>
#include <nn/g3d/g3d_ResMaterialShaderKey.h>
#include <nn/g3d/g3d_ResShaderProgram.h>
#include <nn/g3d/g3d_ResShadingModel.h>
#include <nn/g3d/g3d_ResShapeData.h>
#include <nn/g3d/g3d_ResVertex.h>
#include <nn/gfx/gfx_CommandBuffer.h>
#include <nn/gfx/gfx_GpuAddress.h>
#include <nn/gfx/gfx_StateInfo.h>
#include <nn/util/util_BinTypes.h>
#include <nn/util/util_ResDic.h>

// The gfx helper that converts the gfx enumerations to their NVN counterparts is only declared in
// the SDK's source tree.
#include <gfx/detail/gfx_NvnHelper.h>

#include "common/aglAttributeLocation.h"
#include "common/aglDrawContext.h"
#include "driver/aglGraphicsDriverMgr.h"

namespace agl::g3d {

namespace {

// Builds a default vertex state layout and returns the memory it needs.
size_t calcFetchShaderBufferSize(int attribute_num) {
    nn::gfx::VertexAttributeStateInfo attribute_state_info[16];
    nn::gfx::VertexBufferStateInfo buffer_state_info[16];

    for (int i = 0; i < attribute_num; i++) {
        attribute_state_info[i].SetDefault();
        buffer_state_info[i].SetDefault();
    }

    nn::gfx::VertexStateInfo vertex_state_info;
    vertex_state_info.SetVertexAttributeStateInfoArray(attribute_state_info, attribute_num);
    vertex_state_info.SetVertexBufferStateInfoArray(buffer_state_info, attribute_num);

    return nn::gfx::detail::VertexStateImpl<nn::gfx::DefaultApi>::GetRequiredMemorySize(
        vertex_state_info);
}

}  // namespace

ModelShaderAttribute::ModelShaderAttribute() : mFetchShaderBufferBoundSize(0) {
    mFetchShaderBufferSize = calcFetchShaderBufferSize(cAttributeNum);
    mVertexBufferNum = 0;
    mShaderAttributeNum = 0;
    mAttributeNum = 0;
    std::memset(&mVertexBuffers, 0, sizeof(mVertexBuffers));
}

ModelShaderAttribute::ModelShaderAttribute(int attributeNum) : mFetchShaderBufferBoundSize(0) {
    mFetchShaderBufferSize = calcFetchShaderBufferSize(attributeNum);
    mVertexBufferNum = 0;
    mShaderAttributeNum = 0;
    mAttributeNum = 0;
    std::memset(&mVertexBuffers, 0, sizeof(mVertexBuffers));
}

ModelShaderAttribute::~ModelShaderAttribute() {
    mShaderAttributeNum = 0;
    mAttributeNum = 0;

    if (mVertexState.ToData()->state !=
        nn::gfx::VertexStateImplData<nn::gfx::DefaultApi>::State_NotInitialized)
        mVertexState.Finalize(driver::GraphicsDriverMgr::instance()->getDevice());
}

void ModelShaderAttribute::clear() {
    mVertexBufferNum = 0;

    for (int i = 0; i < cVertexBufferNum; i++)
        mVertexBuffers[i] = VertexBuffer();

    mShaderAttributeNum = 0;
    mAttributeNum = 0;
}

void ModelShaderAttribute::setFetchShaderBuffer(void* buffer, size_t size) {
    mVertexState.SetMemory(buffer, size);
    mFetchShaderBufferBoundSize = size;
}

void ModelShaderAttribute::setVertexBuffer(const nn::gfx::Buffer* buffer, int index, int stride,
                                           int size) {
    mVertexBuffers[index].mStride = stride;
    mVertexBuffers[index].mSize = size;
    mVertexBuffers[index].mBuffer = buffer;
}

void ModelShaderAttribute::bind(const nn::g3d::ResMaterial* material,
                                const nn::g3d::ResShape* shape,
                                const nn::g3d::ResShadingModel* shading_model,
                                const nn::g3d::ResShaderProgram* shader_program) {
    const auto* material_data = reinterpret_cast<const nn::g3d::ResMaterialData*>(material);
    const nn::g3d::ResMaterialShaderKey* shader_key = material_data->mShaderKey;
    if (shader_key == nullptr)
        return;

    const auto* shape_data = reinterpret_cast<const nn::g3d::ResShapeData*>(shape);

    sead::UnsafeArray<Attribute, cAttributeNum> attributes;
    s32 attribute_num = 0;

    for (s32 i = 0; i < shading_model->mAttributeNum; i++) {
        // The shading model names the attribute, the material's shader key maps that name to the
        // name the attribute has in the vertex resource.
        const char* shading_attribute_name = nullptr;
        if (const nn::util::ResDic* shading_attribute_dic = shading_model->mAttributeDic)
            shading_attribute_name = shading_attribute_dic->GetKey(i).data();

        const nn::util::ResDic* attribute_dic = shader_key->mAttributeDic;
        if (attribute_dic == nullptr)
            continue;

        const s32 attribute_index = attribute_dic->FindIndex(shading_attribute_name);
        if (attribute_index == nn::util::ResDic::Npos)
            continue;

        nn::util::BinString* const* attribute_names = shader_key->mAttributeNames;
        if (attribute_names == nullptr)
            continue;

        const nn::util::BinString* attribute_name = attribute_names[attribute_index];

        const nn::g3d::ResShadingModel::Attribute& shading_attribute =
            shading_model->mAttributes[i];
        if (shading_attribute.mLocation == -1)
            continue;

        // Attributes the shader program does not read are not bound.
        if (shader_program != nullptr && (shader_program->getAttributeMask() & (1u << i)) == 0)
            continue;

        const agl::AttributeLocation location(attribute_name->GetData(),
                                              shading_attribute.mLocation);

        Attribute& attribute = attributes[attribute_num];
        attribute.mLocation = location;
        attribute.mName = location.getName();

        const nn::util::ResDic* vertex_attribute_dic = shape_data->mResVertex->mAttributeDic;
        attribute.mIndex = vertex_attribute_dic != nullptr ?
                               vertex_attribute_dic->FindIndex(attribute_name->GetData()) :
                               nn::util::ResDic::Npos;
        attribute_num++;
    }

    bind_(shape_data->mResVertex, attributes, attribute_num);
}

// NON_MATCHING: the pointers that walk the bound attributes and the vertex attributes are
// allocated the other way round than in the original, and a few loads and stores that do not
// depend on each other (the vertex buffer setup and the vertex state info) are scheduled in a
// different order; the same fields are read and written and the same calls are made.
void ModelShaderAttribute::bind_(const nn::g3d::ResVertex* vertex,
                                 const sead::UnsafeArray<Attribute, cAttributeNum>& attributes,
                                 int attribute_num) {
    mVertexBufferNum = 0;

    // The index of the vertex buffer state of every vertex buffer of the vertex resource, or -1
    // if no attribute of the buffer has been bound yet.
    s32 buffer_state_indices[cVertexBufferNum];

    // The attributes the shading model declares that the vertex resource has, in the order of the
    // shading model.
    sead::UnsafeArray<Attribute, cAttributeNum> bound_attributes;
    s32 bound_attribute_num = 0;

    for (s32 i = 0; i < cVertexBufferNum; i++)
        buffer_state_indices[i] = -1;

    for (s32 i = 0; i < attribute_num; i++) {
        if (!attributes[i].mLocation.isValid())
            continue;
        if (attributes[i].mIndex == -1)
            continue;

        Attribute& bound_attribute = bound_attributes[bound_attribute_num++];
        bound_attribute.mIndex = attributes[i].mIndex;
        bound_attribute.mLocation = attributes[i].mLocation;
        bound_attribute.mName = attributes[i].mName;
    }

    mShaderAttributeNum = attribute_num;
    mAttributeNum = bound_attribute_num;

    nn::gfx::VertexAttributeStateInfo attribute_state_info[cAttributeNum];
    nn::gfx::VertexBufferStateInfo buffer_state_info[cVertexBufferNum];

    for (s32 i = 0; i < bound_attribute_num; i++) {
        const nn::g3d::ResVertex::Attribute& vertex_attribute =
            vertex->mAttributes[bound_attributes[i].mIndex];

        const u8 vertex_buffer_index = vertex_attribute.mBufferIndex;
        s32 buffer_index = vertex_buffer_index;
        if (buffer_index >= cVertexBufferNum)
            buffer_index = 0;

        s32 buffer_state_index = buffer_state_indices[buffer_index];
        if (buffer_state_index == -1) {
            buffer_state_index = mVertexBufferNum;
            buffer_state_indices[buffer_index] = buffer_state_index;

            VertexBuffer& vertex_buffer = mVertexBuffers[buffer_state_index];
            vertex_buffer.mBuffer = vertex->mBuffers[vertex_buffer_index];
            vertex_buffer.mStride = vertex->mVertexBuffers[vertex_buffer_index].mStride;
            vertex_buffer.mSize = vertex->mBufferInfos[vertex_buffer_index].GetSize();

            buffer_state_info[mVertexBufferNum].SetDefault();
            buffer_state_info[mVertexBufferNum].SetStride(mVertexBuffers[mVertexBufferNum].mStride);
            mVertexBufferNum++;
        }

        const nn::gfx::AttributeFormat format = vertex_attribute.mFormat;
        const u16 offset = vertex_attribute.mOffset;
        const s8 shader_slot = bound_attributes[i].mLocation.getLocation(cShaderType_Vertex);

        attribute_state_info[i].SetDefault();
        attribute_state_info[i].SetBufferIndex(buffer_state_index);
        attribute_state_info[i].SetFormat(format);
        attribute_state_info[i].SetOffset(offset);
        attribute_state_info[i].SetShaderSlot(shader_slot);
        attribute_state_info[i].SetNamePtr(nullptr);

        const u16 gfx_format = static_cast<u16>(nn::gfx::detail::Nvn::GetAttributeFormat(format));
        mVertexAttributes[i].mFormat = static_cast<u16>(format);
        mVertexAttributes[i].mGfxFormat = gfx_format;
        mVertexAttributes[i].mOffset = offset;
        mVertexAttributes[i].mShaderSlot = shader_slot;
        mVertexAttributes[i].mBufferIndex = static_cast<u8>(buffer_state_index);
    }

    nn::gfx::VertexStateInfo vertex_state_info;
    vertex_state_info.SetVertexAttributeStateInfoArray(attribute_state_info, mAttributeNum);
    vertex_state_info.SetVertexBufferStateInfoArray(buffer_state_info, mVertexBufferNum);

    mFetchShaderBufferSize =
        nn::gfx::detail::VertexStateImpl<nn::gfx::DefaultApi>::GetRequiredMemorySize(
            vertex_state_info);

    if (mVertexState.ToData()->state !=
        nn::gfx::VertexStateImplData<nn::gfx::DefaultApi>::State_NotInitialized)
        mVertexState.Finalize(driver::GraphicsDriverMgr::instance()->getDevice());

    if (mAttributeNum != 0)
        mVertexState.Initialize(driver::GraphicsDriverMgr::instance()->getDevice(),
                                vertex_state_info, nullptr);
}

void ModelShaderAttribute::activateVertexAttribute(agl::DrawContext* draw_context) const {
    if (mAttributeNum == 0)
        return;

    nn::gfx::detail::CommandBufferImpl<nn::gfx::DefaultApi>* command_buffer =
        draw_context->getCommandBuffer();
    command_buffer->SetVertexState(&mVertexState);
}

// NON_MATCHING: the local nn::gfx::GpuAddress is zeroed inline in the original, while here its
// zeroing goes through the out-of-line nn::gfx::GpuAddress constructor; the loop pointer is also
// allocated to a different register.
void ModelShaderAttribute::activateVertexBuffer(agl::DrawContext* draw_context) const {
    if (mAttributeNum == 0)
        return;
    if (mVertexBufferNum == 0)
        return;

    nn::gfx::detail::CommandBufferImpl<nn::gfx::DefaultApi>* command_buffer =
        draw_context->getCommandBuffer();

    for (int i = 0; i < mVertexBufferNum; i++) {
        nn::gfx::GpuAddress gpu_address;
        mVertexBuffers[i].mBuffer->GetGpuAddress(&gpu_address);
        command_buffer->SetVertexBuffer(i, gpu_address, mVertexBuffers[i].mStride,
                                        mVertexBuffers[i].mSize);
    }
}

int ModelShaderAttribute::searchAttributeIndex(int shader_slot) const {
    if (mAttributeNum == 0)
        return -1;

    for (int i = 0; i < mAttributeNum; i++) {
        if (mVertexAttributes[i].mShaderSlot == shader_slot)
            return i;
    }

    return -1;
}

u8 ModelShaderAttribute::getAttributeBufferIndex(int index) const {
    return mVertexAttributes[index].mBufferIndex;
}

u16 ModelShaderAttribute::getAttributeFormat(int index) const {
    return mVertexAttributes[index].mGfxFormat;
}

u16 ModelShaderAttribute::getAttributeOffset(int index) const {
    return mVertexAttributes[index].mOffset;
}

u32 ModelShaderAttribute::getVertexBufferStride(int index) const {
    return mVertexBuffers[index].mStride;
}

u32 ModelShaderAttribute::getVertexBufferSize(int index) const {
    return mVertexBuffers[index].mSize;
}

u16 ModelShaderAttribute::getFetchShaderBufferSize() const {
    return mFetchShaderBufferSize;
}

void* ModelShaderAttribute::getFetchShaderBuffer() {
    return mVertexState.GetMemory();
}

// NON_MATCHING: the two array-pointer stores of the local vertex state info are merged into one
// pair store here, while the original stores and schedules them separately.
void ModelShaderAttribute::flushVertexBuffer() {
    nn::gfx::VertexAttributeStateInfo attribute_state_info[cAttributeNum];
    nn::gfx::VertexBufferStateInfo buffer_state_info[cVertexBufferNum];

    for (int i = 0; i < mVertexBufferNum; i++) {
        buffer_state_info[i].SetDefault();
        buffer_state_info[i].SetStride(mVertexBuffers[i].mStride);
    }

    for (int i = 0; i < mAttributeNum; i++) {
        attribute_state_info[i].SetDefault();
        attribute_state_info[i].SetBufferIndex(mVertexAttributes[i].mBufferIndex);
        attribute_state_info[i].SetFormat(
            static_cast<nn::gfx::AttributeFormat>(mVertexAttributes[i].mFormat));
        attribute_state_info[i].SetOffset(mVertexAttributes[i].mOffset);
        attribute_state_info[i].SetShaderSlot(mVertexAttributes[i].mShaderSlot);
        attribute_state_info[i].SetNamePtr(nullptr);
    }

    nn::gfx::VertexStateInfo vertex_state_info;
    vertex_state_info.SetVertexAttributeStateInfoArray(attribute_state_info, mAttributeNum);
    vertex_state_info.SetVertexBufferStateInfoArray(buffer_state_info, mVertexBufferNum);

    if (mAttributeNum != 0) {
        if (mVertexState.ToData()->state !=
            nn::gfx::VertexStateImplData<nn::gfx::DefaultApi>::State_NotInitialized)
            mVertexState.Finalize(driver::GraphicsDriverMgr::instance()->getDevice());

        mVertexState.Initialize(driver::GraphicsDriverMgr::instance()->getDevice(),
                                vertex_state_info, nullptr);
    }
}

bool ModelShaderAttribute::isSameVertexAttribute(const ModelShaderAttribute& other) const {
    if (mAttributeNum != other.mAttributeNum)
        return false;

    for (int i = 0; i < mAttributeNum; i++) {
        if (mVertexAttributes[i].mShaderSlot != other.mVertexAttributes[i].mShaderSlot)
            return false;
        if (mVertexAttributes[i].mBufferIndex != other.mVertexAttributes[i].mBufferIndex)
            return false;
        if (mVertexAttributes[i].mGfxFormat != other.mVertexAttributes[i].mGfxFormat)
            return false;
        if (mVertexAttributes[i].mOffset != other.mVertexAttributes[i].mOffset)
            return false;
    }

    return true;
}

}  // namespace agl::g3d
