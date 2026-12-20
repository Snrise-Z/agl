#include "g3d/aglMaterialObj.h"

#include <nn/g3d/g3d_ResMaterialData.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>

#include "nn/g3d/MaterialObjData.h"

namespace agl::g3d {

namespace {

nn::gfx::detail::BufferImpl<nn::gfx::ApiVariationNvn8>*
getBuffer(nn::g3d::MaterialObjData* material_obj, s32 index) {
    if ((material_obj->mFlags & 1) == 0)
        return nullptr;

    nn::gfx::detail::BufferImpl<nn::gfx::ApiVariationNvn8>* buffer = material_obj->mBufferArray;
    return buffer != nullptr ? buffer + index : nullptr;
}

}  // namespace

nn::gfx::ResTexture* MaterialObj::GetResTexture(const nn::g3d::MaterialObj* material_obj,
                                                s32 index) {
    const auto* obj = reinterpret_cast<const nn::g3d::MaterialObjData*>(material_obj);

    const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* texture_view =
        obj->mTextureViewArray[index];
    if (texture_view == nullptr)
        return nullptr;

    return static_cast<nn::gfx::ResTexture*>(texture_view->ToData()->userPtr);
}

nn::gfx::ResTexture* MaterialObj::GetResTexture(nn::g3d::MaterialObj* material_obj, s32 index) {
    return GetResTexture(static_cast<const nn::g3d::MaterialObj*>(material_obj), index);
}

const char* MaterialObj::GetResTextureName(const nn::g3d::MaterialObj* material_obj, s32 index) {
    const auto* obj = reinterpret_cast<const nn::g3d::MaterialObjData*>(material_obj);
    return obj->mResMaterial->mTextureNameArray[index]->GetData();
}

// NON_MATCHING: the callback call is if-converted into a combined compare-and-branch; the same
// callback is invoked under the same condition.
void MaterialObj::SetResTexture(nn::g3d::MaterialObj* material_obj, s32 index,
                                nn::gfx::ResTexture* res_texture) {
    auto* obj = reinterpret_cast<nn::g3d::MaterialObjData*>(material_obj);

    const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* old_texture_view =
        obj->mTextureViewArray[index];

    const void* new_texture_view = res_texture->ToData().pTextureView.Get();
    const u64 descriptor = res_texture->ToData().userDescriptorSlot.value;

    const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* texture_view =
        static_cast<const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>*>(
            new_texture_view);
    obj->mTextureViewArray[index] = texture_view;
    obj->mDescriptorArray[index] = descriptor;

    if (old_texture_view != texture_view && obj->mTextureViewChangeCallback != nullptr)
        obj->mTextureViewChangeCallback(obj, index);
}

// NON_MATCHING: the loop is strength-reduced to one induction variable and a smaller stack frame;
// the same texture slots are copied and the same callback is invoked.
void MaterialObj::ClearTexture(nn::g3d::MaterialObj* material_obj) {
    auto* obj = reinterpret_cast<nn::g3d::MaterialObjData*>(material_obj);

    const nn::g3d::ResMaterialData* res_material = obj->mResMaterial;
    const u8 count = res_material->mTextureCount;

    for (s32 i = 0; i < count; ++i) {
        const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* old_texture_view =
            obj->mTextureViewArray[i];
        const nn::gfx::detail::TextureViewImpl<nn::gfx::ApiVariationNvn8>* texture_view =
            res_material->mTextureViewArray[i];

        obj->mTextureViewArray[i] = texture_view;
        obj->mDescriptorArray[i] = res_material->mDescriptorArray[i];

        if (old_texture_view != texture_view && obj->mTextureViewChangeCallback != nullptr)
            obj->mTextureViewChangeCallback(obj, i);
    }
}

void* MaterialObj::Map(nn::g3d::MaterialObj* material_obj, s32 index) {
    auto* obj = reinterpret_cast<nn::g3d::MaterialObjData*>(material_obj);
    return getBuffer(obj, index)->Map();
}

void MaterialObj::FlushAndUnmap(nn::g3d::MaterialObj* material_obj, s32 index) {
    auto* obj = reinterpret_cast<nn::g3d::MaterialObjData*>(material_obj);
    getBuffer(obj, index)->FlushMappedRange(0, obj->mBufferSize);
    getBuffer(obj, index)->Unmap();
}

}  // namespace agl::g3d
