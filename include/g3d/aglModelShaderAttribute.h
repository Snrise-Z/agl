#pragma once

#include <basis/seadTypes.h>
#include <container/seadSafeArray.h>
#include <prim/seadSafeString.h>

#include <nn/gfx/detail/gfx_State-api.nvn.8.h>
#include <nn/gfx/gfx_Buffer.h>
#include <nn/gfx/gfx_Common.h>
#include <nn/gfx/gfx_Device.h>
#include <nn/gfx/gfx_Types.h>

#include "KingSystem/Utils/Types.h"

namespace agl {
class DrawContext;
}

namespace nn::g3d {
class ResMaterial;
class ResShape;
class ResShadingModel;
class ResShaderProgram;
class ResVertex;
}  // namespace nn::g3d

namespace agl::g3d {

/// Holds the vertex attribute state and fetch shader buffer of one shader assignment.
class ModelShaderAttribute {
public:
    /// One attribute of a shader, as found in the shading model.
    struct Attribute {
        s32 mIndex;              // 0x00
        u32 _4;                  // 0x04 (alignment)
        s32 mLocationIndex;      // 0x08
        sead::SafeString mName;  // 0x10
    };
    KSYS_CHECK_SIZE_NX150(Attribute, 0x20);

    ModelShaderAttribute();
    explicit ModelShaderAttribute(int attributeNum);
    ~ModelShaderAttribute();

    void clear();
    void setFetchShaderBuffer(void* buffer, size_t size);
    void bind(const nn::g3d::ResMaterial* material, const nn::g3d::ResShape* shape,
              const nn::g3d::ResShadingModel* shading_model,
              const nn::g3d::ResShaderProgram* shader_program);

    void setVertexBuffer(const nn::gfx::Buffer* buffer, int index, int stride, int size);
    void activateVertexAttribute(agl::DrawContext* draw_context) const;
    void activateVertexBuffer(agl::DrawContext* draw_context) const;

    int searchAttributeIndex(int shader_slot) const;
    u8 getAttributeBufferIndex(int index) const;
    u16 getAttributeFormat(int index) const;
    u16 getAttributeOffset(int index) const;
    u32 getVertexBufferStride(int index) const;
    u32 getVertexBufferSize(int index) const;
    u16 getFetchShaderBufferSize() const;
    void* getFetchShaderBuffer();
    void flushVertexBuffer();

    bool isSameVertexAttribute(const ModelShaderAttribute& other) const;

private:
    static const int cVertexBufferNum = 16;
    static const int cAttributeNum = 16;

    /// One vertex buffer bound to the shader.
    struct VertexBuffer {
        const nn::gfx::detail::BufferImpl<nn::gfx::DefaultApi>* mBuffer;  // 0x0
        u32 mStride;                                                      // 0x8
        u32 mSize;                                                        // 0xc
    };
    KSYS_CHECK_SIZE_NX150(VertexBuffer, 0x10);

    /// One attribute of the vertex state that was built from the shading model.
    struct VertexAttribute {
        u16 mFormat;      // 0x0
        u16 mGfxFormat;   // 0x2
        u16 mOffset;      // 0x4
        u8 mShaderSlot;   // 0x6
        u8 mBufferIndex;  // 0x7
    };
    KSYS_CHECK_SIZE_NX150(VertexAttribute, 0x8);

    void bind_(const nn::g3d::ResVertex* vertex,
               const sead::UnsafeArray<Attribute, cAttributeNum>& attributes, int shader_slot);

    u8 mVertexBufferNum;                                                 // 0x000
    u16 mFetchShaderBufferBoundSize;                                     // 0x002
    VertexBuffer mVertexBuffers[cVertexBufferNum];                       // 0x008
    nn::gfx::detail::VertexStateImpl<nn::gfx::DefaultApi> mVertexState;  // 0x108
    VertexAttribute mVertexAttributes[cAttributeNum];                    // 0x128
    u8 mShaderSlot;                                                      // 0x1a8
    u8 mAttributeNum;                                                    // 0x1a9
    u16 mFetchShaderBufferSize;                                          // 0x1aa
};
KSYS_CHECK_SIZE_NX150(ModelShaderAttribute, 0x1b0);

}  // namespace agl::g3d
