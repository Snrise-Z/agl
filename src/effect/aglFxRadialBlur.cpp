#include "effect/aglFxRadialBlur.h"

#include <new>

#include <math/seadMathCalcCommon.h>

#include "KingSystem/Graphics/aglTextureDataAccessor.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace sead {
// The blur contexts are allocated with sead::Buffer::tryAllocBuffer, whose instantiation for this
// element type is emitted by sead itself; declaring it extern keeps this translation unit from
// emitting a second, equally-named weak copy of the function.
extern template bool Buffer<agl::fx::RadialBlur::Context>::tryAllocBuffer(s32, Heap*, s32);
}  // namespace sead

namespace agl::fx {

namespace {

/// The number of vertices one ring of the blur disc is made of.
constexpr s32 cNumAround = 32;
/// The number of rings of the blur disc, the centre vertex being the inner one.
constexpr s32 cNumRing = 4;

}  // namespace

RadialBlur::BlurParameter::BlurParameter()
    : mPosition(sead::Vector3f::zero), mBias(10.0f), mAttenuation(0.2f), mIsEnable(true),
      mDepthOffset(0.0f), mIsUseColor(true), mDivideNum(5), mSampleNum(6), mMode(1), mScale(0.5f),
      mIteration(8) {
    mValues[0].set(sead::Vector4f::ones);
    mValues[1].set(sead::Vector4f::ones);
    mValues[2].set(sead::Vector4f::ones);
    mValues[3].set(sead::Vector4f::ones);
    mValues[3].w = 0.0f;
}

RadialBlur::RadialBlur() {
    mSharedData.mUsedNum = 0;
}

RadialBlur::~RadialBlur() {
    mContext.freeBuffer();
    mSharedData.mElements.freeBuffer();
    mSharedData.mVisibility.freeBuffer();
}

// NON_MATCHING: identical logic; this build compares element_num against zero instead of one and
// keeps the size of the visibility buffer in a different temporary, which reorders the arguments
// of the allocation.
void RadialBlur::initialize(int view_num, int element_num, sead::Heap* heap) {
    mContext.tryAllocBuffer(view_num, heap, 8);

    for (s32 i = 0; i < view_num; i++) {
        Context& context = mContext[i];
        context.mScreenParams.tryAllocBuffer(element_num, heap, 8);
        context.mIndices.tryAllocBuffer(element_num, heap, 8);
        context.mTextureData.initialize_(TextureType::cTextureType_2D,
                                         TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, 1, 1, 1,
                                         1, TextureAttribute(0), MultiSampleType(0), true);
    }

    initVertex_(cNumAround, cNumRing, heap);
    initIndex_(cNumAround, cNumRing, heap);

    mSharedData.mUsedNum = 0;

    if (element_num >= 1) {
        mSharedData.mElements.tryAllocBuffer(element_num, heap, 8);
        mSharedData.mVisibility.setBuffer(element_num,
                                          new (heap, 8, std::nothrow) u32[element_num]());
    }

    // A mask with every bit set makes an element visible from every view.
    for (s32 i = 0; i < element_num; i++)
        mSharedData.mVisibility[i] = -1;

    mSharedData.mFlags = 0;

    mSharedData.mDebugTexturePage.setUp(view_num, sead::SafeString("RadialBlur"), heap);
}

// The disc is drawn as a triangle fan around the centre vertex followed by the quads between two
// neighbouring rings.
// NON_MATCHING: identical logic; this build keeps the offset of the vertex as a running counter
// with the centre vertex folded into the store address, multiplies the radius with the cosine
// before computing the sine, and reserves different stack slots for the temporary GPU addresses.
void RadialBlur::initVertex_(int num_around, int num_ring, sead::Heap* heap) {
    const s32 vertex_num = (num_ring - 1) * num_around + 1;
    mVertex.allocBuffer_(sizeof(Vertex) * vertex_num, heap, 8, MemoryAttribute::Default);
    GPUMemAddr<Vertex> vtx_addr(mVertex, 0);

    reinterpret_cast<Vertex*>(mVertex.getAlignmentAddress())[0].mPosition = sead::Vector2f::zero;

    s32 row = 1;
    for (s32 ring = 1; ring < num_ring; ring++) {
        const f32 radius = static_cast<f32>(ring) / (static_cast<f32>(num_ring) - 1.0f) * 0.5f;
        for (s32 i = 0; i < num_around; i++) {
            const f32 angle =
                static_cast<f32>(i) * (sead::Mathf::pi() * 2.0f) / static_cast<f32>(num_around);
            const f32 x = radius * sead::Mathf::cos(angle);
            const f32 y = radius * sead::Mathf::sin(angle);
            Vertex* vtx = reinterpret_cast<Vertex*>(mVertex.getAlignmentAddress());
            vtx[row + i].mPosition.x = x;
            vtx[row + i].mPosition.y = y;
        }
        row += num_around;
    }

    mVertexBuffer.setUpBuffer(GPUMemAddr<Vertex>(mVertex, 0).getVoidAddr(), sizeof(Vertex),
                              mVertex.getMemoryBufferSize());
    mVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 0, false);

    mSharedData.mVertexAttribute.create(1, heap);
    mSharedData.mVertexAttribute.setVertexStream(0, &mVertexBuffer, 0);
    mSharedData.mVertexAttribute.setUp();
}

// NON_MATCHING: identical logic; the compiler keeps the counters of the triangle fan and of the
// quads in different temporaries and computes the wrap-around of the last quad column before its
// first index instead of before its last one.
void RadialBlur::initIndex_(int num_around, int num_ring, sead::Heap* heap) {
    const s32 index_num = (6 * num_ring - 9) * num_around;
    mIndex.allocBuffer_(sizeof(u16) * index_num, heap, 8, MemoryAttribute::Default);
    GPUMemAddr<u16> idx_addr(mIndex, 0);

    // The fan of triangles around the centre vertex.
    for (s32 i = 0; i < num_around; i++) {
        const s32 fan = i * 3;
        reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[fan + 0] = 0;
        reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[fan + 1] = static_cast<u16>(i + 1);
        reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[fan + 2] =
            static_cast<u16>(i + 1 == num_around ? 1 : i + 2);
    }

    // The quads between two neighbouring rings.
    s32 index = 3 * num_around;
    for (s32 ring = 1; ring < num_ring - 1; ring++) {
        const s32 inner_base = (ring - 1) * num_around + 1;
        const s32 outer_base = ring * num_around + 1;
        for (s32 i = 0; i < num_around; i++) {
            const s32 quad = index + i * 6;
            const s32 next = i == num_around - 1 ? 0 : i + 1;
            reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[quad + 0] =
                static_cast<u16>(inner_base + i);
            reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[quad + 1] =
                static_cast<u16>(outer_base + next);
            reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[quad + 2] =
                static_cast<u16>(inner_base + next);
            reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[quad + 3] =
                static_cast<u16>(inner_base + i);
            reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[quad + 4] =
                static_cast<u16>(outer_base + i);
            reinterpret_cast<u16*>(mIndex.getAlignmentAddress())[quad + 5] =
                static_cast<u16>(outer_base + next);
        }
        index += 6 * num_around;
    }

    mSharedData.mIndexStream.setUpStream_(
        GPUMemAddr<u16>(mIndex, 0).getVoidAddr(), cIndexStreamFormat_U16,
        static_cast<u32>(mIndex.getMemoryBufferSize() / sizeof(u16)));
    mSharedData.mIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLES);
}

void RadialBlur::calc() {}

void RadialBlur::calcView(int view_index, const sead::Matrix34f& view,
                          const sead::Matrix44f& projection) {
    mContext[view_index].calc(mSharedData, view, projection);
}

void RadialBlur::updateGPU() {}

void RadialBlur::updateViewGPU(int) {}

void RadialBlur::draw(DrawContext* draw_context, int view_index, const RenderBuffer& render_buffer,
                      const TextureData& texture_data) const {
    mContext[view_index].draw(draw_context, view_index, mSharedData, render_buffer, texture_data);
}

// NON_MATCHING: identical logic; this build also loads the render buffer into the argument
// register of the updateHalfBuffer call although that argument is unused, and moves the remaining
// arguments into their registers in a different order.
void RadialBlur::draw2D(DrawContext* draw_context, int view_index,
                        const RenderBuffer& render_buffer, const TextureData& texture_data,
                        const TextureData&) const {
    mContext[view_index].allocHalfBufferTexture(draw_context, texture_data);
    mContext[view_index].updateHalfBuffer(draw_context, view_index, mSharedData, render_buffer,
                                          texture_data);
    mContext[view_index].draw2D(draw_context, view_index, mSharedData, render_buffer,
                                *mContext[view_index].mHalfBufferTexture);

    const Context& context = mContext[view_index];
    if (context.mHalfBufferTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mHalfBufferTexture);
        context.mHalfBufferTexture = nullptr;
    }
}

// NON_MATCHING: identical logic; this build schedules the texture format and the name of the
// allocation after the height computation and copies the image address of the new texture as three
// eight-byte halves in reverse order instead of field by field.
void RadialBlur::allocReduceTexture(DrawContext* draw_context, int view_index,
                                    const TextureData& texture_data) const {
    const Context& context = mContext[view_index];
    if (context.mReduceTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mReduceTexture);
        context.mReduceTexture = nullptr;
    }

    utl::DynamicTextureAllocator* allocator = utl::DynamicTextureAllocator::instance();

    const u32 width = sead::Mathu::max(texture_data.getWidth(), 1);
    const u32 height = sead::Mathi::max(texture_data.getMinHeight_(), texture_data.getHeight());

    context.mReduceTexture =
        allocator->alloc(draw_context, sead::SafeString("radial_blur"),
                         texture_data.getTextureFormat(), width, height, 1, nullptr,
                         static_cast<utl::DynamicTextureAllocator::AllocateType>(0), true, false);
    context.mReduceAddr =
        static_cast<const TextureDataAccessor*>(context.mReduceTexture)->mImageAddr;
}

void RadialBlur::freeReduceTexture(int view_index) const {
    const Context& context = mContext[view_index];
    if (context.mReduceTexture != nullptr) {
        utl::DynamicTextureAllocator::instance()->free(context.mReduceTexture);
        context.mReduceTexture = nullptr;
    }
}

}  // namespace agl::fx
