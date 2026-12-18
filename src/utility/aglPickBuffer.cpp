#include "utility/aglPickBuffer.h"

#include <cstring>

#include <nn/g3d/g3d_MaterialObj.h>
#include <nn/g3d/g3d_ResMaterial.h>

#include "common/aglTextureEnum.h"
#include "gsys/gsysResMaterialParamArea.h"
#include "nn/g3d/MaterialObjData.h"
#include "nn/g3d/ModelObjResView.h"
#include "nn/g3d/ModelObjView.h"
#include "nn/g3d/ResMaterialData.h"
#include "nn/g3d/ResModelData.h"
#include "utility/aglDynamicTextureAllocator.h"

namespace agl::utl {

namespace {

constexpr u32 cColorEntryStride = 0x100;
constexpr u32 cVertexStateMemoryStride = 0x400;
constexpr u64 cUniformBlockSize = 0xb0;
constexpr u64 cColorDataFlushSize = 4;
constexpr s32 cMemBlockAlignment = 0x100;

}  // namespace

// NON_MATCHING: the compiler lays out the stack frame differently, encodes the signed limit tests
// in an equivalent form, and generates a different element-construction loop for the two inlined
// buffer allocations; the same allocations, constructions and cleanup paths are emitted.
bool PickBuffer::initPickBufferResources(sead::Heap* heap, const InitArg& arg) {
    mMaxMaterialDrawEntries = arg.mMaxMaterialDrawEntries;
    mMaxShapeDrawEntries = arg.mMaxShapeDrawEntries;
    mColorWidth = arg.mColorWidth;
    mColorHeight = arg.mColorHeight;
    mUseIndexColor = arg.mUseIndexColor;

    if (mMaxMaterialDrawEntries < 1)
        return false;

    if (!mMaterialDrawEntries.tryAllocBuffer(mMaxMaterialDrawEntries, heap, 8))
        return false;

    if (mMaxShapeDrawEntries < 1) {
        mMaterialDrawEntries.freeBuffer();
        return false;
    }

    if (!mShapeDrawEntries.tryAllocBuffer(mMaxShapeDrawEntries, heap, 8)) {
        mMaterialDrawEntries.freeBuffer();
        return false;
    }

    mColorEntryStride = cColorEntryStride;
    mColorMemBlockSize = static_cast<u32>(mMaxMaterialDrawEntries) * cColorEntryStride;
    if (!mColorMemBlock.tryAllocBuffer_(mColorMemBlockSize, heap, cMemBlockAlignment,
                                        MemoryAttribute::Default)) {
        mShapeDrawEntries.freeBuffer();
        mMaterialDrawEntries.freeBuffer();
        return false;
    }

    GPUMemAddrBase color_addr(mColorMemBlock, 0);
    if (!color_addr.isValid()) {
        mShapeDrawEntries.freeBuffer();
        mMaterialDrawEntries.freeBuffer();
        return false;
    }

    mVertexStateMemoryStride = cVertexStateMemoryStride;
    mVertexStateMemorySize = static_cast<u32>(mMaxShapeDrawEntries) * cVertexStateMemoryStride;
    mVertexStateMemory = static_cast<u8*>(heap->alloc(mVertexStateMemorySize, 4));
    if (mVertexStateMemory == nullptr) {
        mShapeDrawEntries.freeBuffer();
        mMaterialDrawEntries.freeBuffer();
        mColorMemBlock.freeBuffer();
        return false;
    }

    mUniformMemBlock.allocBuffer_(cUniformBlockSize, heap, cMemBlockAlignment,
                                  MemoryAttribute::Default);
    GPUMemAddrBase uniform_addr(mUniformMemBlock, 0);
    if (!uniform_addr.isValid()) {
        mShapeDrawEntries.freeBuffer();
        mMaterialDrawEntries.freeBuffer();
        mColorMemBlock.freeBuffer();
        heap->free(mVertexStateMemory);
        mVertexStateMemory = nullptr;
        return false;
    }

    mUniformBlock.createDirect(uniform_addr.getVoidAddr(), cUniformBlockSize);
    mInitialized = true;
    return true;
}

void PickBuffer::allocPickColorTexture(agl::DrawContext* draw_context) {
    if (!mInitialized || mColorTexture != nullptr)
        return;

    mColorTexture = DynamicTextureAllocator::instance()->allocWithoutContext(
        draw_context, "pick_color", agl::TextureFormat::cTextureFormat_R16_G16_B16_A16_uNorm,
        mColorWidth, mColorHeight, 1, nullptr,
        // AllocateType 2 selects the temporary render-target allocation path.
        static_cast<DynamicTextureAllocator::AllocateType>(2), true, false);
}

// NON_MATCHING: the compiler keeps the loop counter in a different form (counting one past the
// started index) and schedules the resource and material pointer loads differently; the same
// materials are added in the same order.
bool PickBuffer::addModelDrawEntries(nn::g3d::ModelObj* model_obj, u64 color,
                                     agl::UniformBlock* uniform_block, u32 offset) {
    if (!mInitialized)
        return false;

    if (mNumMaterialDrawEntries >= static_cast<u32>(mMaxMaterialDrawEntries))
        return false;
    if (mNumShapeDrawEntries >= static_cast<u32>(mMaxShapeDrawEntries))
        return false;

    const auto* model_view = reinterpret_cast<const nn::g3d::ModelObjView*>(model_obj);
    const u16 num_materials = model_view->mNumMaterials;
    if (num_materials == 0)
        return true;

    u32 i = 0;
    while (i < num_materials &&
           mNumMaterialDrawEntries < static_cast<u32>(mMaxMaterialDrawEntries)) {
        if (mNumShapeDrawEntries >= static_cast<u32>(mMaxShapeDrawEntries))
            break;

        nn::g3d::MaterialObj* material_obj = &model_view->mMaterials[i];
        const auto* material_data = reinterpret_cast<const nn::g3d::MaterialObjData*>(material_obj);
        const auto* res_model =
            reinterpret_cast<const nn::g3d::ModelObjResView*>(model_obj)->mResModel;

        addMaterialDrawEntry(
            model_obj, res_model, material_obj,
            reinterpret_cast<const nn::g3d::ResMaterial*>(material_data->mResMaterial), i, color,
            uniform_block, offset);
        ++i;
    }
    return true;
}

// NON_MATCHING: the compiler allocates registers and stack slots differently and schedules
// independent entry stores, dictionary lookups, and loop setup in a different order; the same
// helper is called with the same arguments and the same bytes are written to the pick data.
void PickBuffer::addMaterialDrawEntry(nn::g3d::ModelObj* model_obj,
                                      const nn::g3d::ResModel* res_model,
                                      nn::g3d::MaterialObj* material_obj,
                                      const nn::g3d::ResMaterial* res_material, u32 material_index,
                                      u64 color, agl::UniformBlock* uniform_block, u32 offset) {
    MaterialDrawEntry& entry = mMaterialDrawEntries[mNumMaterialDrawEntries];
    entry.mModelObj = model_obj;
    entry.mResModel = res_model;
    entry.mMaterialObj = material_obj;
    entry.mResMaterial = res_material;
    entry.mMaterialIndex = material_index;
    entry.mShapeDrawEntryIndex = mNumShapeDrawEntries;

    const auto* params = reinterpret_cast<const gsys::ResMaterialParamArea*>(res_material);
    entry.mTextureIndex = params->pTextureDic != nullptr ? params->pTextureDic->FindIndex("_a0") :
                                                           nn::util::ResDic::Npos;
    entry.mTexMtx0ParamIndex =
        params->pDic != nullptr ? params->pDic->FindIndex("tex_mtx0") : nn::util::ResDic::Npos;

    GPUMemAddrBase color_addr(mColorMemBlock, mNumMaterialDrawEntries * mColorEntryStride);
    auto* pick_data = reinterpret_cast<MaterialPickData*>(color_addr.getAlignmentAddress());

    if (mUseIndexColor) {
        const u32 pick_id = material_index + 1;
        pick_data->mColor.r = static_cast<f32>(pick_id >> 16) / 65535.0f;
        pick_data->mColor.g = static_cast<f32>(pick_id & 0xffff) / 65535.0f;
    } else {
        pick_data->mColor.r = static_cast<f32>(color >> 48) / 65535.0f;
        pick_data->mColor.g = static_cast<f32>((color >> 32) & 0xffff) / 65535.0f;
    }
    pick_data->mColor.b = static_cast<f32>((color >> 16) & 0xffff) / 65535.0f;
    pick_data->mColor.a = static_cast<f32>(color & 0xffff) / 65535.0f;

    const nn::g3d::ResRenderInfo* info = res_material->FindRenderInfo("gsys_alpha_test_enable");
    // Render info type 2 is a string value.
    if (info != nullptr && info->type == 2 && info->valueCount != 0) {
        const char* value = info->pValues.Get()[0].Get()->GetData();
        pick_data->mAlphaTestEnable = std::strcmp(value, "true") == 0 ? 1 : 0;
    } else {
        pick_data->mAlphaTestEnable = 0;
    }

    if (params->pDic != nullptr) {
        const s32 ref_index = params->pDic->FindIndex("gsys_alpha_test_ref_value");
        if (ref_index != nn::util::ResDic::Npos) {
            const u16 value_offset =
                *reinterpret_cast<const u16*>(params->pEntryTable + 32 * ref_index + 0x12);
            pick_data->mAlphaTestRefValue =
                *reinterpret_cast<const f32*>(params->pValues + value_offset);
        }
    }

    pick_data->mTexMtx0[0] = 1.0f;
    pick_data->mTexMtx0[1] = 0.0f;
    pick_data->mTexMtx0[2] = 0.0f;
    pick_data->mTexMtx0[3] = 1.0f;
    pick_data->mTexMtx0[4] = 0.0f;
    pick_data->mTexMtx0[5] = 0.0f;
    pick_data->mTexMtx0[6] = 0.0f;
    pick_data->mTexMtx0[7] = 0.0f;

    const agl::GPUMemVoidAddr void_addr = color_addr.getVoidAddr();
    color_addr.flushCPUCache(cColorDataFlushSize);

    if (entry.mUniformBlock.mTotalSize != 0) {
        entry.mUniformBlock.setBuffer(void_addr, 1, 1);
        GPUMemAddrBase block_addr(entry.mUniformBlock.mMemAddr, entry.mUniformBlock.mViewStride *
                                                                    entry.mUniformBlock.mViewIndex *
                                                                    entry.mUniformBlock.mStride);
        block_addr.flushCPUCache(entry.mUniformBlock.mSize);
    } else {
        entry.mUniformBlock.createDirect(void_addr, sizeof(MaterialPickData));
    }

    const u16 num_shapes = reinterpret_cast<const nn::g3d::ResModelData*>(res_model)->mShapeCount;
    if (num_shapes != 0) {
        u32 shape_offset = 0;
        u16 remaining = num_shapes;
        do {
            if (mNumShapeDrawEntries >= static_cast<u32>(mMaxShapeDrawEntries))
                break;

            const auto* shape = reinterpret_cast<const nn::g3d::ResShape*>(
                reinterpret_cast<const u8*>(
                    reinterpret_cast<const nn::g3d::ResModelData*>(res_model)->mShapes) +
                shape_offset);
            if (shape->mMaterialIndex == material_index) {
                ShapeDrawEntry& shape_entry = mShapeDrawEntries[mNumShapeDrawEntries];
                const auto* shape_view = reinterpret_cast<const nn::g3d::ResShapeView*>(shape);
                void* memory = mVertexStateMemory + mNumShapeDrawEntries * mVertexStateMemoryStride;
                setupShapeDrawEntry(&shape_entry, memory, shape_view->mVertexBlock);
                shape_entry.mUniformBlock = uniform_block;
                shape_entry.mUniformBlockOffset = offset;
                ++mNumShapeDrawEntries;
            }

            shape_offset += sizeof(nn::g3d::ResShape);
            --remaining;
        } while (remaining != 0);
    }

    ++mNumMaterialDrawEntries;
}

bool PickBuffer::tryAddMaterialDrawEntry(const nn::g3d::ResModel* res_model,
                                         const nn::g3d::ResMaterial* res_material,
                                         u32 material_index, u64 color,
                                         agl::UniformBlock* uniform_block, u32 offset) {
    if (!mInitialized)
        return false;
    if (mNumMaterialDrawEntries >= static_cast<u32>(mMaxMaterialDrawEntries))
        return false;
    if (mNumShapeDrawEntries >= static_cast<u32>(mMaxShapeDrawEntries))
        return false;

    addMaterialDrawEntry(nullptr, res_model, nullptr, res_material, material_index, color,
                         uniform_block, offset);
    return true;
}

}  // namespace agl::utl
