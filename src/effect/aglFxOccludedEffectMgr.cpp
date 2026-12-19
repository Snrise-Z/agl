#include "KingSystem/Graphics/aglFxOccludedEffectMgr.h"

#include <nn/g3d/g3d_ResFile.h>
#include <nn/gfx/gfx_ResTexture.h>
#include <nn/gfx/gfx_ResTextureData.h>
#include <nn/util/util_ResDic.h>

#include "g3d/aglNW4FToNN.h"
#include "g3d/aglTextureDataInitializerG3D.h"

namespace agl::fx {

OccludedEffectMgr::CreateArg::~CreateArg() {}

s32 OccludedEffectMgr::CreateArg::searchPresetTypeIndex(const OfxBase::PresetBase* preset,
                                                        int preset_type_index) const {
    preset_type_index = static_cast<u32>(preset_type_index) < 0x80 ? preset_type_index : 0;

    const s32 num = mPresetNum[preset_type_index];
    if (num < 1)
        return -1;

    for (s32 i = 0; i < num; ++i) {
        // Both cast helpers look the preset up themselves, so it is fetched twice.
        if (!sead::IsDerivedFrom<OfxBase::PresetBase>(
                mpPresetBuffer->getObject(mPresetType[preset_type_index], i)))
            continue;

        const OfxBase::PresetBase* other = sead::DynamicCast<OfxBase::PresetBase>(
            mpPresetBuffer->getObject(mPresetType[preset_type_index], i));
        if (other->getEnvObjName() == preset->getEnvObjName())
            return i;
    }

    return -1;
}

OccludedEffectMgr::TextureInfo::~TextureInfo() = default;

OccludedEffectMgr::TextureInfo::Placement::Placement(s32 index, TextureInfo* texture_info)
    : mIndex(index), mRefTexIndex(-1),
      mRefTexName(sead::FixedSafeString<64>(sead::SafeString::cEmptyString),
                  sead::FormatFixedSafeString<64>("RefTexName%d", index), "参照テクスチャ名",
                  texture_info),
      mIsQuarter(false, sead::FormatFixedSafeString<64>("IsQuarter%d", index), "1/4テクスチャ",
                 texture_info) {}

bool OccludedEffectMgr::Resource::setupWithBinary(void* binary, const sead::SafeString& name) {
    if (mBinary != nullptr) {
        nn::g3d::ResFile* res_file = nn::g3d::ResFile::ResCast(mBinary);
        g3d::ResFile::Cleanup(res_file);
    }

    mHasEmbeddedAglofx = false;
    mBinary = binary;

    nn::g3d::ResFile* res_file = nn::g3d::ResFile::ResCast(binary);
    g3d::ResFile::Setup(res_file);

    mName.copy(name);

    s32 num_tex_info = g3d::ResFile::GetTextureCount(res_file);
    if (num_tex_info > mTexInfo.size())
        num_tex_info = mTexInfo.size();
    mNumTexInfo = num_tex_info;
    for (s32 i = 0; i < mNumTexInfo; ++i) {
        nn::gfx::ResTexture& res_texture = g3d::ResFile::GetTexture(res_file, i);
        g3d::TextureDataInitializerG3D::initialize(&mTexInfo[i].mTextureData, res_texture);
        mTexInfo[i].mSampler.applyTextureData(mTexInfo[i].mTextureData);
        mTexInfo[i].mName.copy(sead::SafeString(res_texture.ToData().pName.Get()->GetData()));
    }

    const u16 num_embedded_files = res_file->mExternalFileCount;
    for (s32 i = 0; i < num_embedded_files; ++i) {
        const nn::util::ResDic* dic =
            reinterpret_cast<const nn::util::ResDic*>(res_file->mEmbeddedFilesDictOffset);
        const char* embedded_file_name = dic != nullptr ? dic->GetKey(i).data() : nullptr;
        sead::FixedSafeString<256> embedded_name(embedded_file_name);
        if (embedded_name.findIndex(".baglofx") >= 0) {
            mHasEmbeddedAglofx = true;
            mEmbeddedFile = reinterpret_cast<void*>(res_file->mEmbeddedFilesOffset + i * 0x10);
            mAglofxName.copy(embedded_name);
            mAglofxName.chop(sead::SafeString("baglofx").calcLength());
            mAglofxName.append(sead::SafeString("aglofx"));
        }
    }

    return true;
}

// NON_MATCHING: the logic, stores and the unused GPUMemAddrBase constructions are all identical to
// the original; only the prologue/stack frame layout and the scheduling of the address temporaries
// (needed to pass GPUMemVoidAddr to ConstGPUMemVoidAddr) differ.
void OccludedEffectMgr::createVtxStream_(sead::Heap* heap) {
    auto getVtx = [](GPUMemBlock<Vtx>& block) {
        return reinterpret_cast<Vtx*>(block.getAlignmentAddress());
    };
    auto getIndex = [](GPUMemBlock<u16>& block) {
        return reinterpret_cast<u16*>(block.getAlignmentAddress());
    };

    // The quad is a single face with the whole texture mapped onto it.
    mQuadVertexMemBlock.allocBuffer_(0x400, heap, 8, MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase addr_quad(mQuadVertexMemBlock, 0);
    getVtx(mQuadVertexMemBlock)[0].mPosition.set(-1.0f, -1.0f);
    getVtx(mQuadVertexMemBlock)[1].mPosition.set(1.0f, -1.0f);
    getVtx(mQuadVertexMemBlock)[2].mPosition.set(-1.0f, 1.0f);
    getVtx(mQuadVertexMemBlock)[3].mPosition.set(1.0f, 1.0f);
    getVtx(mQuadVertexMemBlock)[0].mTexCoord.set(0.0f, 1.0f);
    getVtx(mQuadVertexMemBlock)[1].mTexCoord.set(1.0f, 1.0f);
    getVtx(mQuadVertexMemBlock)[2].mTexCoord.set(0.0f, 0.0f);
    getVtx(mQuadVertexMemBlock)[3].mTexCoord.set(1.0f, 0.0f);
    mQuadVertexBuffer.setUpBuffer(GPUMemAddrBase(mQuadVertexMemBlock, 0).getVoidAddr(), sizeof(Vtx),
                                  sizeof(Vtx) * 4);
    mQuadVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 0,
                                  false);
    mQuadVertexBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 8,
                                  false);

    // The quad index list of the triangle strip around the face.
    mQuadIndexMemBlock.allocBuffer_(0x10, heap, 8, MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase addr_quad_index(mQuadIndexMemBlock, 0);
    getIndex(mQuadIndexMemBlock)[0] = 0;
    getIndex(mQuadIndexMemBlock)[1] = 1;
    getIndex(mQuadIndexMemBlock)[2] = 2;
    getIndex(mQuadIndexMemBlock)[3] = 3;
    mQuadIndexStream.setUpStream_(GPUMemAddrBase(mQuadIndexMemBlock, 0).getVoidAddr(),
                                  cIndexStreamFormat_U16, 4);
    mQuadIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLE_STRIP);

    // The double quad uses the same positions but twice the texture coordinates.
    mQuadVertexMemBlockDouble.allocBuffer_(0x400, heap, 8, MemoryAttribute::Default);
    GPUMemAddrBase addr_quad_double(mQuadVertexMemBlockDouble, 0);
    for (s32 i = 0; i < 4; ++i) {
        getVtx(mQuadVertexMemBlockDouble)[i].mPosition = getVtx(mQuadVertexMemBlock)[i].mPosition;
        getVtx(mQuadVertexMemBlockDouble)[i].mTexCoord =
            getVtx(mQuadVertexMemBlock)[i].mTexCoord * 2.0f;
    }
    mQuadVertexBufferDouble.setUpBuffer(GPUMemAddrBase(mQuadVertexMemBlockDouble, 0).getVoidAddr(),
                                        sizeof(Vtx), sizeof(Vtx) * 4);
    mQuadVertexBufferDouble.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 0,
                                        false);
    mQuadVertexBufferDouble.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 8,
                                        false);

    mQuadIndexMemBlockDouble.allocBuffer_(0x10, heap, 8, MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase addr_quad_index_double(mQuadIndexMemBlockDouble, 0);
    for (s32 i = 0; i < 4; ++i)
        getIndex(mQuadIndexMemBlockDouble)[i] = getIndex(mQuadIndexMemBlock)[i];
    mQuadIndexStreamDouble.setUpStream_(GPUMemAddrBase(mQuadIndexMemBlockDouble, 0).getVoidAddr(),
                                        cIndexStreamFormat_U16, 4);
    mQuadIndexStreamDouble.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLE_STRIP);

    // The octagon is a triangle strip around the perimeter of the mesh.
    const f32 cTan22_5 = 0.41421354f;
    const f32 cSin45 = 0.70710678f;
    const f32 cOneMinusSin45 = 0.29289322f;
    mOctagonVertexMemBlock.allocBuffer_(0x800, heap, 8, MemoryAttribute::Default);
    GPUMemAddrBase addr_octagon(mOctagonVertexMemBlock, 0);
    getVtx(mOctagonVertexMemBlock)[0].mPosition.set(-cTan22_5, -1.0f);
    getVtx(mOctagonVertexMemBlock)[1].mPosition.set(cTan22_5, -1.0f);
    getVtx(mOctagonVertexMemBlock)[2].mPosition.set(1.0f, -cTan22_5);
    getVtx(mOctagonVertexMemBlock)[3].mPosition.set(1.0f, cTan22_5);
    getVtx(mOctagonVertexMemBlock)[4].mPosition.set(cTan22_5, 1.0f);
    getVtx(mOctagonVertexMemBlock)[5].mPosition.set(-cTan22_5, 1.0f);
    getVtx(mOctagonVertexMemBlock)[6].mPosition.set(-1.0f, cTan22_5);
    getVtx(mOctagonVertexMemBlock)[7].mPosition.set(-1.0f, -cTan22_5);
    getVtx(mOctagonVertexMemBlock)[0].mTexCoord.set(cOneMinusSin45, 1.0f);
    getVtx(mOctagonVertexMemBlock)[1].mTexCoord.set(cSin45, 1.0f);
    getVtx(mOctagonVertexMemBlock)[2].mTexCoord.set(1.0f, cSin45);
    getVtx(mOctagonVertexMemBlock)[3].mTexCoord.set(1.0f, cOneMinusSin45);
    getVtx(mOctagonVertexMemBlock)[4].mTexCoord.set(cSin45, 0.0f);
    getVtx(mOctagonVertexMemBlock)[5].mTexCoord.set(cOneMinusSin45, 0.0f);
    getVtx(mOctagonVertexMemBlock)[6].mTexCoord.set(0.0f, cOneMinusSin45);
    getVtx(mOctagonVertexMemBlock)[7].mTexCoord.set(0.0f, cSin45);
    mOctagonVertexBuffer.setUpBuffer(GPUMemAddrBase(mOctagonVertexMemBlock, 0).getVoidAddr(),
                                     sizeof(Vtx), sizeof(Vtx) * 8);
    mOctagonVertexBuffer.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 0,
                                     false);
    mOctagonVertexBuffer.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_float, 8,
                                     false);

    mOctagonIndexMemBlock.allocBuffer_(0x20, heap, 8, MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase addr_octagon_index(mOctagonIndexMemBlock, 0);
    getIndex(mOctagonIndexMemBlock)[0] = 0;
    getIndex(mOctagonIndexMemBlock)[1] = 1;
    getIndex(mOctagonIndexMemBlock)[2] = 7;
    getIndex(mOctagonIndexMemBlock)[3] = 2;
    getIndex(mOctagonIndexMemBlock)[4] = 6;
    getIndex(mOctagonIndexMemBlock)[5] = 3;
    getIndex(mOctagonIndexMemBlock)[6] = 5;
    getIndex(mOctagonIndexMemBlock)[7] = 4;
    mOctagonIndexStream.setUpStream_(GPUMemAddrBase(mOctagonIndexMemBlock, 0).getVoidAddr(),
                                     cIndexStreamFormat_U16, 8);
    mOctagonIndexStream.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLE_STRIP);

    mOctagonVertexMemBlockDouble.allocBuffer_(0x800, heap, 8, MemoryAttribute::Default);
    GPUMemAddrBase addr_octagon_double(mOctagonVertexMemBlockDouble, 0);
    for (s32 i = 0; i < 8; ++i) {
        getVtx(mOctagonVertexMemBlockDouble)[i].mPosition =
            getVtx(mOctagonVertexMemBlock)[i].mPosition;
        getVtx(mOctagonVertexMemBlockDouble)[i].mTexCoord =
            getVtx(mOctagonVertexMemBlock)[i].mTexCoord * 2.0f;
    }
    mOctagonVertexBufferDouble.setUpBuffer(
        GPUMemAddrBase(mOctagonVertexMemBlockDouble, 0).getVoidAddr(), sizeof(Vtx),
        sizeof(Vtx) * 8);
    mOctagonVertexBufferDouble.setUpStream(0, VertexStreamFormat::cVertexStreamFormat_R32_G32_float,
                                           0, false);
    mOctagonVertexBufferDouble.setUpStream(1, VertexStreamFormat::cVertexStreamFormat_R32_G32_float,
                                           8, false);

    mOctagonIndexMemBlockDouble.allocBuffer_(0x20, heap, 8, MemoryAttribute::Default);
    // The original builds, but does not use, this address here.
    GPUMemAddrBase addr_octagon_index_double(mOctagonIndexMemBlockDouble, 0);
    for (s32 i = 0; i < 8; ++i)
        getIndex(mOctagonIndexMemBlockDouble)[i] = getIndex(mOctagonIndexMemBlock)[i];
    mOctagonIndexStreamDouble.setUpStream_(
        GPUMemAddrBase(mOctagonIndexMemBlockDouble, 0).getVoidAddr(), cIndexStreamFormat_U16, 8);
    mOctagonIndexStreamDouble.setDrawPrimitive(NVN_DRAW_PRIMITIVE_TRIANGLE_STRIP);
}

}  // namespace agl::fx
