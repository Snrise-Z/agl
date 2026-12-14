#include "g3d/aglModelShaderAttribute.h"

#include <cstring>

#include <nn/gfx/gfx_CommandBuffer.h>
#include <nn/gfx/gfx_GpuAddress.h>
#include <nn/gfx/gfx_StateInfo.h>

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
    mShaderSlot = 0;
    mAttributeNum = 0;
    std::memset(&mVertexBuffers, 0, sizeof(mVertexBuffers));
}

ModelShaderAttribute::ModelShaderAttribute(int attributeNum) : mFetchShaderBufferBoundSize(0) {
    mFetchShaderBufferSize = calcFetchShaderBufferSize(attributeNum);
    mVertexBufferNum = 0;
    mShaderSlot = 0;
    mAttributeNum = 0;
    std::memset(&mVertexBuffers, 0, sizeof(mVertexBuffers));
}

ModelShaderAttribute::~ModelShaderAttribute() {
    mShaderSlot = 0;
    mAttributeNum = 0;

    if (mVertexState.ToData()->state !=
        nn::gfx::VertexStateImplData<nn::gfx::DefaultApi>::State_NotInitialized)
        mVertexState.Finalize(driver::GraphicsDriverMgr::instance()->getDevice());
}

void ModelShaderAttribute::clear() {
    mVertexBufferNum = 0;

    for (int i = 0; i < cVertexBufferNum; i++)
        mVertexBuffers[i] = VertexBuffer();

    mShaderSlot = 0;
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
