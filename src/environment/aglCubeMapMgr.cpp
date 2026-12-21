#include "environment/aglCubeMapMgr.h"

#include <nvn/nvn.h>
#include <nvn/nvn_FuncPtrInline.h>
#include <basis/seadNew.h>
#include <filedevice/seadFileDevice.h>
#include <filedevice/seadFileDeviceMgr.h>
#include <gfx/seadFrameBuffer.h>
#include <gfx/seadGraphicsContext.h>
#include <gfx/seadViewport.h>
#include <heap/seadExpHeap.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadMatrix.h>
#include <prim/seadSafeString.h>
#include <stream/seadRamStream.h>

#include "common/aglDrawContext.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglShaderProgram.h"
#include "common/aglTextureData.h"
#include "common/aglTextureDataSerializer.h"
#include "common/aglUniformLocation.h"
#include "detail/aglFileIOMgr.h"
#include "detail/aglPrivateResource.h"
#include "detail/aglShaderHolder.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "utility/aglDevTools.h"
#include "utility/aglDynamicTextureAllocator.h"
#include "utility/aglPrimitiveShape.h"
#include "utility/aglPrimitiveTexture.h"
#include "utility/aglVertexAttributeHolder.h"

#include "Game/seadXmlDocument.h"

namespace agl::env {

namespace {

/// The file name suffix of each cube map face, in CubeMapFace order.
const char* const cCubeMapFaceSuffix[] = {
    "+x.tga", "-x.tga", "+y.tga", "-y.tga", "+z.tga", "-z.tga",
};

/// The shader program the debug spheres and illuminants of the reserved units are drawn with.
constexpr s32 cDebugCubeMapProgramIndex = 103;

/// The shader program that extracts one mip level of a cube map into the array slices of a 2D
/// array texture.
constexpr s32 cCubeMapHeadExtractProgramIndex = 96;

/// The shader programs that convolve the extracted cube map into a single texel.
constexpr s32 cCubeMapHeadConvoluteFirstProgramIndex = 97;
constexpr s32 cCubeMapHeadConvoluteOtherProgramIndex = 98;

/// The shader program that encodes the dynamic range of a cube map face.
constexpr s32 cCubeMapHDREncodeProgramIndex = 99;

/// Draws the indices of an index stream with the vertex attribute and shader that are active.
void drawIndexStream(DrawContext* draw_context, const IndexStream& index_stream) {
    const u32 num_indices = index_stream.getNumIndices();
    if (num_indices == 0)
        return;

    const NVNdrawPrimitive primitive = index_stream.getDrawPrimitive();
    NVNcommandBuffer* command_buffer =
        draw_context->getCommandBuffer()->ToData()->pNvnCommandBuffer;
    const NVNbufferAddress addr = nvnBufferGetAddress(index_stream.getBufferObj());
    nvnCommandBufferDrawElements(command_buffer, primitive,
                                 static_cast<NVNindexType>(index_stream.getFormat()), num_indices,
                                 addr);
}

/// The aspect ratio of a projection: the ratio of the length of its second row, which holds the
/// vertical scale, to the length of its first row, which holds the horizontal scale.
inline f32 calcProjectionAspect(const sead::Matrix44f& matrix) {
    const f32 horizontal_scale = matrix.m[0][0] * matrix.m[0][0] + matrix.m[0][1] * matrix.m[0][1] +
                                 matrix.m[0][2] * matrix.m[0][2];
    const f32 vertical_scale = matrix.m[1][0] * matrix.m[1][0] + matrix.m[1][1] * matrix.m[1][1] +
                               matrix.m[1][2] * matrix.m[1][2];
    return sead::Mathf::sqrt(vertical_scale) / sead::Mathf::sqrt(horizontal_scale);
}

}  // namespace

const char* CubeMapMgr::getUnitName(ReservedUnit* unit) const {
    return unit->mName->cstr();
}

s32 CubeMapMgr::getUnitIndex(ReservedUnit* unit) const {
    return unit->mUnitIndex;
}

// NON_MATCHING: the logic is identical; sead::SafeStringBase::isEqual calls assureTerminationImpl_
// explicitly before inlining cstr(), which the original does not do, so one extra
// termination-assurance call on the unit name is emitted.
s32 CubeMapMgr::searchUnitIndex(const sead::SafeString& name) const {
    for (auto it = mReservedUnits.begin(); it != mReservedUnits.end(); ++it) {
        if (it->mName.ref() == name)
            return it->mUnitIndex;
    }
    return -1;
}

CubeMap* CubeMapMgr::getCubeMap(ReservedUnit* unit) const {
    return unit->mCubeMap;
}

void CubeMapMgr::setUnitPosition(ReservedUnit* unit, const sead::Vector3f& position) {
    unit->mPosition.ref() = position;
}

const sead::Vector3f& CubeMapMgr::getUnitPosition(const ReservedUnit* unit) const {
    return unit->mPosition.ref();
}

f32 CubeMapMgr::getUnitNear(const ReservedUnit* unit) const {
    return unit->mNear.ref();
}

f32 CubeMapMgr::getUnitFar(const ReservedUnit* unit) const {
    return unit->mFar.ref();
}

void CubeMapMgr::setUnitBufferClear(ReservedUnit* unit, bool clear) {
    unit->mFlags = clear ? unit->mFlags | 2u : unit->mFlags & ~2u;
}

bool CubeMapMgr::isUnitRenderingFinished(const ReservedUnit* unit) const {
    if ((unit->mFlags & 1) == 0)
        return false;

    return !unit->mUpdateRequestNode.isLinked();
}

void CubeMapMgr::pushUpdateRequestAll() {
    for (auto& unit : mReservedUnits)
        pushUpdateRequest(&unit);
}

void CubeMapMgr::eraseUpdateRequestAll() {
    mUpdateRequestMutex.lock();
    mUpdateRequestList.clear();
    mUpdateRequestMutex.unlock();
}

// NON_MATCHING: only the pairing and order of the independent stores into the update agent
// differ.
void CubeMapMgr::popUpdateRequest(UpdateAgent* agent, bool, u32 face_index) {
    mUpdateRequestMutex.lock();

    ReservedUnit* unit = mUpdateRequestList.popFront();

    if (unit->mRemainingRepetitionNum == 0)
        unit->mRemainingRepetitionNum = unit->mRenderingRepetitionNum.ref();
    if (unit->mRenderingRepetitionNum.ref() == unit->mRemainingRepetitionNum &&
        (unit->mFlags & 4) != 0)
        unit->mPosition.ref() = mUnitPosition;

    unit->mHDREncodeType = mHDREncodeType;
    unit->mHdrCoeff = mHdrCoeff;
    unit->mHdrCoeffMax = mHdrCoeffMax;

    agent->mCreatorUnit = mCreatorUnit;
    agent->mFilterUnit = mFilterUnit;
    agent->mCubeMapMgr = this;
    agent->mReservedUnit = unit;
    if (face_index == 0xffffffffu)
        face_index = agent->mFaceIndex;
    agent->mFaceIndex = face_index;
    agent->mAppliedFaceIndex = 0xffffffffu;
    agent->mRenderMode = mUnitRenderMode;
    agent->mFinished = false;

    if (unit->mRenderingRepetitionNum.ref() == unit->mRemainingRepetitionNum) {
        agent->mPosition = unit->mPosition.ref();
        agent->mNear = unit->mNear.ref();
        agent->mFar = unit->mFar.ref();
        unit->mFlags &= ~1u;
    }

    if (unit->mRemainingRepetitionNum > 1u || (unit->mFlags & 8) != 0)
        pushUpdateRequest(unit);

    mUpdateRequestMutex.unlock();
}

void CubeMapMgr::rebindIlluminant() {
    for (auto& unit : mReservedUnits)
        unit.rebindIlluminantInfo();
}

void CubeMapMgr::addIlluminantEntity(const sead::SafeString& name, const sead::Vector3f* position) {
    IlluminantEntity& entity = mIlluminantEntities[mIlluminantEntityNum++];
    entity.mName = name;
    entity.mPosition = position;
}

void CubeMapMgr::addIlluminantTexture(const sead::SafeString& name, const TextureSampler* texture) {
    IlluminantTexture& illuminant = mIlluminantTextures[mIlluminantTextureNum++];
    illuminant.mName = name;
    illuminant.mTexture = texture;
}

CubeMapMgr::Unit::~Unit() {
    if (mCubeMapIsOwned && mCubeMap != nullptr) {
        delete mCubeMap;
        mCubeMap = nullptr;
    }
}

void CubeMapMgr::Unit::initialize(sead::Heap* heap, CubeMapMgr* mgr) {
    mCubeMapMgr = mgr;
    mCubeMap = new (heap, 8) CubeMap;

    mAddrA.invalidate();
    mSizeA = 0;
    mAddrB.invalidate();
    mSizeB = 0;

    mUnitIndex = -1;
    mCubeMapArrayIndex = -1;
    mCubeMapIsOwned = false;
}

// NON_MATCHING: the logic is identical, including every call and allocation; the compiler forms
// the address of mAddrB one instruction earlier and keeps the rounded conversion-texture address
// and the copy it hands to setImagePtr in the opposite stack slots.
void CubeMapMgr::Unit::initialize(sead::Heap* heap, CubeMapMgr* mgr, GPUMemVoidAddr addr, u32 size,
                                  GPUMemVoidAddr addr2, u32 size2) {
    mCubeMapMgr = mgr;
    mCubeMap = new (heap, 8) CubeMap;

    // The cube map and the conversion texture both describe the same GPU address layout.
    mAddrA = *reinterpret_cast<const GPUMemAddrBase*>(&addr);
    mSizeA = size;
    mAddrB = *reinterpret_cast<const GPUMemAddrBase*>(&addr2);
    mSizeB = size2;

    if (mAddrB.isValid())
        initializeConvertTexture_();

    mUnitIndex = -1;
    mCubeMapArrayIndex = -1;
    mCubeMapIsOwned = true;
}

// NON_MATCHING: the logic is identical, including every call and allocation; the compiler forms
// the address of mAddrB one instruction earlier and keeps the rounded conversion-texture address
// and the copy it hands to setImagePtr in the opposite stack slots.
void CubeMapMgr::Unit::initialize([[maybe_unused]] sead::Heap* heap, CubeMapMgr* mgr,
                                  CubeMap* cube_map, GPUMemVoidAddr addr, u32 size) {
    mCubeMapMgr = mgr;
    mCubeMap = cube_map;

    mAddrA.invalidate();
    mSizeA = 0;
    mAddrB = *reinterpret_cast<const GPUMemAddrBase*>(&addr);
    mSizeB = size;

    if (mAddrB.isValid())
        initializeConvertTexture_();

    mUnitIndex = -1;
    mCubeMapArrayIndex = -1;
    mCubeMapIsOwned = false;
}

void CubeMapMgr::Unit::reformat(const agl::TextureData& texture_data) {
    if (mCubeMapIsOwned)
        return;

    mCubeMap->initialize(texture_data);
}

void CubeMapMgr::Unit::reformat(agl::TextureFormat format, u32 size, u32 mip_level_num) {
    if (!mCubeMapIsOwned)
        return;

    mCubeMap->initialize(mAddrA.getVoidAddr(), mSizeA, format, size, mip_level_num);
}

void CubeMapMgr::Unit::initializeConvertTexture_() {
    mConvertTexture.initialize_(agl::TextureType::cTextureType_2D,
                                agl::TextureFormat::cTextureFormat_R32_float, 1, 1, 1, 1,
                                agl::TextureAttribute(0), agl::MultiSampleType(0), true);

    GPUMemAddrBase addr = mAddrB;
    addr.roundUp(sead::Mathi::max(static_cast<s32>(mConvertTexture.getAlignment()), 0x20));
    mConvertTexture.setImagePtr(addr.getVoidAddr(), 0);
}

// NON_MATCHING: the logic is identical; the compiler schedules the inlined sead string and
// render target helpers in a different order and reuses stack slots differently. The scratch
// command strings are also built with sead::BufferedSafeString over heap buffers because
// sead::HeapSafeString's fixed-size constructor is not declared in this repository.
void CubeMapMgr::Unit::outputFile(agl::DrawContext* /*draw_context*/,
                                  const sead::SafeString& file_path, HDREncodeType encode_type,
                                  bool create_ftxb) {
    if (file_path.isEmpty())
        return;

    CubeMap* cube_map = mCubeMap;
    TextureSampler& sampler = cube_map->mTextureSampler;

    // Rendering one mip level of the cube map forces the sampler to read that level; the previous
    // clamp values are restored once the output is done.
    const f32 saved_lod_clamp_min = sampler.mSamplerObject.mLodClampMin;
    const f32 saved_lod_clamp_max = sampler.mSamplerObject.mLodClampMax;
    const f32 saved_lod_bias = sampler.mSamplerObject.mLodBias;

    sead::Heap* heap = detail::PrivateResource::instance()->getDebugHeap();

    sead::FixedSafeString<260> path;
    detail::NormalizePath(&path, file_path, '/', false);

    // The per-face file name is built in the unused tail of the normalized path buffer.
    const s32 path_len = path.calcLength();
    sead::BufferedSafeString file_name(path.getBuffer() + path_len,
                                       path.getBufferSize() - path_len);

    agl::DrawContext draw_context;
    agl::RenderTargetColor render_target;

    sead::GraphicsContext graphics_context;

    draw_context.setCommandBufferTemporary();
    driver::GraphicsDriverMgr::instance()->waitDrawDone(&draw_context);
    draw_context.flushCommandBuffer();

    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));

    RenderBuffer& render_buffer = cube_map->mRenderBuffer;
    const u32 mip_level_num = sampler.getTextureData().getMipLevelNum();

    for (u32 mip_level = 0; mip_level < mip_level_num; mip_level++) {
        draw_context.setCommandBufferTemporary();

        const u32 width = sead::Mathi::max(sampler.getTextureData().getWidth() >> mip_level, 1);
        const u32 height = sead::Mathi::max(sampler.getTextureData().getMinHeight_(),
                                            sampler.getTextureData().getHeight() >> mip_level);

        TextureData* texture = utl::DynamicTextureAllocator::instance()->allocWithoutContext(
            &draw_context, "output_temp", TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, width,
            height, 1, nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);

        render_target.applyTextureData(*texture);

        render_buffer.setRenderTargetColorNullAll();
        render_buffer.setRenderTargetDepth(nullptr);
        render_buffer.setRenderTargetColor(0, &render_target);
        render_buffer.setPhysicalArea(
            sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width, height)));
        render_buffer.setVirtualSize(sead::Vector2f(width, height));

        driver::GraphicsDriverMgr::instance()->waitDrawDone(&draw_context);
        draw_context.flushCommandBuffer();

        for (u32 face = 0; face < 6; face++) {
            file_name.format("%d%s", mip_level, cCubeMapFaceSuffix[face]);

            draw_context.setCommandBufferTemporary();
            render_target.flushCPUCache();
            render_buffer.bind(&draw_context);

            sead::Viewport viewport(render_buffer);
            viewport.apply(&draw_context, render_buffer);
            graphics_context.apply(&draw_context);

            sampler.mSamplerObject.mLodClampMin = static_cast<f32>(mip_level);
            sampler.setDirtyFlag(8);
            sampler.mSamplerObject.mLodClampMax = static_cast<f32>(mip_level + 1);
            sampler.setDirtyFlag(8);
            sampler.mSamplerObject.mLodBias = 0.0f;
            sampler.setDirtyFlag(8);

            if (!mCubeMapMgr->mCubeMapArraySupported) {
                utl::DevTools::drawTextureCubeMap(&draw_context, sampler, sead::Matrix34f::ident,
                                                  sead::Matrix44f::ident,
                                                  static_cast<CubeMapFace>(face), 0.0f);
            } else {
                utl::DevTools::drawTextureCubeArray(&draw_context, sampler, sead::Matrix34f::ident,
                                                    sead::Matrix44f::ident, mCubeMapArrayIndex,
                                                    static_cast<CubeMapFace>(face), 0.0f);
            }

            driver::GraphicsDriverMgr::instance()->waitDrawDone(&draw_context);
            draw_context.flushCommandBuffer();

            TextureDataSerializeInfo info;
            TextureDataSerializerTGA::serialize(
                &draw_context, &info, TextureDataSerializerTGA::TGAFormat::cTGAFormat_32bit, true,
                render_target, heap, heap);

            sead::FileHandle file_handle;
            sead::FileDevice* device = detail::FileIOMgr::instance()->getFileDevice()->tryOpen(
                &file_handle, path, sead::FileDevice::cFileOpenFlag_WriteOnly, 0);
            u32 written = 0;
            device->tryWrite(&written, &file_handle, info.mBuffer, info.mSize);
            device->tryClose(&file_handle);
            delete info.mBuffer;
        }

        utl::DynamicTextureAllocator::instance()->free(texture);
    }

    path.trim(path_len);

    // The command lines for the external texture converter and the cleanup command are built and
    // then discarded; they are kept because the original builds them as well.
    u8* arguments_buffer = new (heap, 8) u8[0x4000];
    u8* converter_buffer = new (heap, 8) u8[0x4000];
    u8* face_list_buffer = new (heap, 8) u8[0x140];
    sead::BufferedSafeString arguments(reinterpret_cast<char*>(arguments_buffer), 0x4000);
    sead::BufferedSafeString converter(reinterpret_cast<char*>(converter_buffer), 0x4000);
    sead::BufferedSafeString face_list(reinterpret_cast<char*>(face_list_buffer), 0x140);

    arguments.format("%s%d%s --output=%s.ftxb --format=%s --cubemap-back=%s%d%s "
                     "--cubemap-left=%s%d%s --cubemap-right=%s%d%s --cubemap-bottom=%s%d%s "
                     "--cubemap-top=%s%d%s",
                     path.cstr(), 0, "-z.tga", path.cstr(),
                     encode_type == cHDREncodeType_Unorm8 ? "unorm_8_8_8_8" : "unorm_bc3",
                     path.cstr(), 0, "+z.tga", path.cstr(), 0, "-x.tga", path.cstr(), 0, "+x.tga",
                     path.cstr(), 0, "-y.tga", path.cstr(), 0, "+y.tga");

    if (mip_level_num > 1) {
        u32 length = arguments.calcLength();
        for (u32 mip_level = 1; mip_level < mip_level_num; mip_level++) {
            sead::BufferedSafeString tail(arguments.getBuffer() + length,
                                          arguments.getBufferSize() - length);
            length +=
                tail.format(" --cubemap-front%d=%s%d%s --cubemap-back%d=%s%d%s "
                            "--cubemap-left%d=%s%d%s --cubemap-right%d=%s%d%s "
                            "--cubemap-bottom%d=%s%d%s --cubemap-top%d=%s%d%s",
                            mip_level, path.cstr(), mip_level, "-z.tga", mip_level, path.cstr(),
                            mip_level, "+z.tga", mip_level, path.cstr(), mip_level, "-x.tga",
                            mip_level, path.cstr(), mip_level, "+x.tga", mip_level, path.cstr(),
                            mip_level, "-y.tga", mip_level, path.cstr(), mip_level, "+y.tga");
        }
    }

    converter.format(
        "File = %%NINTENDO_SDK_ROOT%%/Tools/Graphics/GraphicsTools/TextureConverter.exe, "
        "NoWindow = True, WindowStyle = Hidden, WaitEnd = True, Arg = %s",
        arguments.getBuffer());

    u32 face_list_length = 0;
    for (u32 mip_level = 0; mip_level < mip_level_num; mip_level++) {
        for (u32 face = 0; face < 6; face++) {
            face_list.format(" \"%s%d%s\"", path.cstr(), mip_level, cCubeMapFaceSuffix[face]);
            detail::ReplaceDirectoryDelimiter(&face_list, '\\', false);

            sead::BufferedSafeString tail(arguments.getBuffer() + face_list_length,
                                          arguments.getBufferSize() - face_list_length);
            face_list_length += tail.copy(face_list);
        }
    }

    converter.format("%s%s", "File = cmd.exe, NoWindow = True, WindowStyle = Hidden, Arg = /C del",
                     arguments.getBuffer());

    delete[] arguments_buffer;
    delete[] converter_buffer;
    delete[] face_list_buffer;

    if (create_ftxb) {
        sead::Heap* xml_heap = sead::ExpHeap::create(0, "cubemap_xml", heap);

        f32 hdr_coeff;
        switch (encode_type) {
        case cHDREncodeType_BC3WithBufferCoeff: {
            const GPUMemVoidAddr addr = mConvertTexture.getImageAddr();
            const u8* image = static_cast<const u8*>(
                nvnMemoryPoolMap(reinterpret_cast<const NVNmemoryPool*>(addr.mMemoryPool)));
            hdr_coeff = *reinterpret_cast<const f32*>(image + addr.mAlignmentAddr);
            break;
        }
        case cHDREncodeType_BC3:
            hdr_coeff = mCubeMapMgr->mHdrCoeff;
            break;
        default:
            hdr_coeff = 1.0f;
            break;
        }

        void* data = nullptr;
        u32 data_size = 0;
        sead::FormatFixedSafeString<260> ftxb_path("%s.ftxb", path.cstr());

        if (detail::LoadFile(&data, &data_size, xml_heap, 0x40, ftxb_path, -1)) {
            sead::RamReadStream stream(data, data_size, sead::Stream::Modes::Binary);
            sead::XmlDocument* document =
                sead::XmlDocument::create(&stream, xml_heap, false, 0x100000);

            sead::XmlElement* texture = document->findElement("/texture");
            if (texture != nullptr) {
                sead::XmlElement* user_data_array =
                    texture->findElementByAbsolutePath_("user_data_array");
                if (user_data_array == nullptr) {
                    user_data_array = new (xml_heap, 8) sead::XmlElement();
                    user_data_array->setName("user_data_array");
                    user_data_array->expandAttributeList(1, xml_heap);
                    user_data_array->addAttribute("length", "0", xml_heap);
                    texture->pushBackChild(user_data_array);
                }

                // Replace the existing HDR coefficient entry, if there is one.
                for (sead::XmlElement* element = user_data_array->getChild(); element != nullptr;
                     element = element->getNext()) {
                    if (element->getName() == "user_data" &&
                        element->findAttributeValue("name") == "hdr_coeff") {
                        detail::DeleteXmlNodeRecursive(element);
                        break;
                    }
                }

                sead::XmlElement* user_data = new (xml_heap, 8) sead::XmlElement();
                sead::XmlElement* user_float = new (xml_heap, 8) sead::XmlElement();

                user_data->setName("user_data");
                user_data->expandAttributeList(2, xml_heap);
                user_data->addAttribute("index", "0", xml_heap);
                user_data->addAttribute("name", "hdr_coeff", xml_heap);

                user_float->setName("user_float");
                user_float->expandAttributeList(1, xml_heap);
                user_float->addAttribute("count", "1", xml_heap);
                sead::FormatFixedSafeString<32> coeff_str("%f", hdr_coeff);
                user_float->setContentString(coeff_str, xml_heap);

                user_data->pushBackChild(user_float);
                user_data_array->pushBackChild(user_data);

                u32 index = 0;
                for (sead::XmlElement* element = user_data_array->getChild(); element != nullptr;
                     element = element->getNext()) {
                    sead::FormatFixedSafeString<32> index_str("%d", index);
                    element->updateAttribute("index", index_str, xml_heap);
                    index++;
                }
                sead::FormatFixedSafeString<32> length_str("%d", index);
                user_data_array->updateAttribute("length", length_str, xml_heap);

                const u32 offset =
                    detail::CheckXMLBinaryPartOffset(static_cast<const u8*>(data), data_size);
                detail::WriteXML(xml_heap, ftxb_path, document,
                                 static_cast<const u8*>(data) + offset, data_size - offset, 0x20,
                                 true);
            }
        }

        xml_heap->destroy();
    }

    sampler.mSamplerObject.mLodClampMin = saved_lod_clamp_min;
    sampler.setDirtyFlag(8);
    sampler.mSamplerObject.mLodClampMax = saved_lod_clamp_max;
    sampler.setDirtyFlag(8);
    sampler.mSamplerObject.mLodBias = saved_lod_bias;
    sampler.setDirtyFlag(8);
}

CubeMapMgr::ReservedUnit::ReservedUnit()
    : mName(sead::FixedSafeString<64>(sead::SafeString::cEmptyString), "name", "name", &mParamObj),
      mPosition(sead::Vector3f::zero, "position", "位置", &mParamObj),
      mNear(utl::DevTools::calcScale(0.1f), "near", "near", &mParamObj),
      mFar(utl::DevTools::calcScale(1000.0f), "far", "far", &mParamObj),
      mIlluminantDist(-1.0f, "illuminant_dist", "", &mParamObj),
      mGaussianRepetitionNum(0, "gaussian_repetition_num", "ぼかしパラメータ", "Min = 0, Max = 20",
                             &mParamObj),
      mDebugMipLevel(0), mDebugSphereScale(utl::DevTools::calcScale(1.0f)),
      mRenderingRepetitionNum(1, "rendering_repetition_num", "レンダリング回数",
                              "Min = 1, Max = 16", &mParamObj),
      mRemainingRepetitionNum(0), mDebugBlinkFrame(0), mHDREncodeType(cHDREncodeType_BC3),
      mHdrCoeff(16.0f), mHdrCoeffMax(1.0f), mIlluminantInfo(), mFlags(0),
      mEnable(false, "enable", "", &mParamObj) {
    mFlags = cFlagBufferClear;
    addObj(&mParamObj, "cubemap_unit");

    clearIlluminantInfo_();
}

CubeMapMgr::ReservedUnit::~ReservedUnit() {}

// A reserved unit renders into the cube map image of the manager, so this overload of the base
// class does not set the unit up.
void CubeMapMgr::ReservedUnit::initialize(sead::Heap* /*heap*/, CubeMapMgr* /*mgr*/) {}

void CubeMapMgr::ReservedUnit::initialize(sead::Heap* heap, CubeMapMgr* mgr, GPUMemVoidAddr addr,
                                          u32 size, GPUMemVoidAddr addr2, u32 size2) {
    // The base class takes the addresses by value; the original hands it fresh copies of the
    // fields.
    Unit::initialize(
        heap, mgr, GPUMemVoidAddr{addr.mMemoryPool, addr.mAlignmentAddr, addr.mAddress}, size,
        GPUMemVoidAddr{addr2.mMemoryPool, addr2.mAlignmentAddr, addr2.mAddress}, size2);
    mColorCorrection.initialize(1, heap, true);
    mColorCorrection.mEnable = false;
    clearIlluminantInfo_();
}

void CubeMapMgr::ReservedUnit::initialize(sead::Heap* heap, CubeMapMgr* mgr, CubeMap* cube_map,
                                          GPUMemVoidAddr addr, u32 size) {
    // The base class takes the address by value; the original hands it a fresh copy of the fields.
    Unit::initialize(heap, mgr, cube_map,
                     GPUMemVoidAddr{addr.mMemoryPool, addr.mAlignmentAddr, addr.mAddress}, size);
    mColorCorrection.initialize(1, heap, true);
    mColorCorrection.mEnable = false;
    clearIlluminantInfo_();
}

// NON_MATCHING: the logic is identical, including every call, allocation and parameter
// registration; only the stack slots the string temporaries are given and the order in which
// independent members are loaded and stored differ.
bool CubeMapMgr::ReservedUnit::preWrite_() const {
    const sead::SafeString empty_str = sead::SafeString::cEmptyString;
    sead::Heap* heap = detail::PrivateResource::instance()->getDebugHeap();
    if (heap == nullptr)
        return false;

    // The parameter objects are filled in from the state of the unit, so the parameters have to be
    // written even though preWrite_() is const.
    ReservedUnit* unit = const_cast<ReservedUnit*>(this);

    unit->mIlluminantDist = -1.0f;
    unit->mIlluminantSave.tryAllocBuffer(8, heap);

    for (s32 i = 0; i < 8; i++) {
        IlluminantSave& save = unit->mIlluminantSave[i];
        const IlluminantInfo& info = unit->mIlluminantInfo[i];
        // Illuminants that have not been bound to an entity of the scene are left out.
        if (info.mEntity == nullptr)
            continue;

        sead::FormatFixedSafeString<32> name("illuminantinfo_%d", i);
        unit->addObj(&save, name);

        save.mEnable.initializeParameter(info.mEnable, "enable", "", &save);
        save.mReferEntity.initializeParameter(info.mEntity->mName, "refer_entity", "", &save);
        save.mReferTex.initializeParameter(
            info.mTexture != nullptr ? info.mTexture->mName : empty_str, "refer_tex", "", &save);
        save.mIntensity.initializeParameter(info.mIntensity, "intensity", "", &save);
        save.mScale.initializeParameter(info.mScale, "scale", "", &save);
        save.mColor.initializeParameter(info.mColor, "color", "", &save);
        save.mDistance.initializeParameter(info.mDistance, "distance", "", &save);
        save.mBlendType.initializeParameter(static_cast<s32>(info.mBlendType), "blend_type", "",
                                            &save);
    }

    unit->mEnable = unit->mReservedNode.isLinked();
    return true;
}

// NON_MATCHING: the logic is identical; the buffer pointer of the save objects is read before the
// entity check instead of after it.
void CubeMapMgr::ReservedUnit::postWrite_() const {
    ReservedUnit* unit = const_cast<ReservedUnit*>(this);

    for (s32 i = 0; i < 8; i++) {
        if (unit->mIlluminantInfo[i].mEntity == nullptr)
            continue;
        unit->removeObj(&unit->mIlluminantSave[i]);
    }

    unit->mIlluminantSave.freeBuffer();
}

// NON_MATCHING: the logic is identical, including every call, allocation and parameter
// registration; only the stack slots the string temporaries are given and the order in which
// independent members are loaded and stored differ.
bool CubeMapMgr::ReservedUnit::preRead_() {
    const sead::SafeString empty_str = sead::SafeString::cEmptyString;
    const sead::Color4f color = sead::Color4f::cWhite;
    sead::Heap* heap = detail::PrivateResource::instance()->getWorkHeap();

    mIlluminantDist = -1.0f;
    mIlluminantSave.tryAllocBuffer(8, heap);

    for (s32 i = 0; i < 8; i++) {
        IlluminantSave& save = mIlluminantSave[i];
        sead::FormatFixedSafeString<32> name("illuminantinfo_%d", i);
        addObj(&save, name);

        save.mEnable.initializeParameter(true, "enable", "", &save);
        save.mReferEntity.initializeParameter(empty_str, "refer_entity", "", &save);
        save.mReferTex.initializeParameter(empty_str, "refer_tex", "", &save);
        save.mIntensity.initializeParameter(0.0f, "intensity", "", &save);
        save.mScale.initializeParameter(0.0f, "scale", "", &save);
        save.mColor.initializeParameter(color, "color", "", &save);
        save.mBlendType.initializeParameter(0, "blend_type", "", &save);
        save.mDistance.initializeParameter(3000.0f, "distance", "", &save);
    }

    return true;
}

// NON_MATCHING: the logic is identical, including every call, load and store and the size of the
// function; only the assignment of registers and the scheduling of independent instructions
// (the sign extension of the illuminant search index and the order of the stores that release
// the parameter objects) differ.
void CubeMapMgr::ReservedUnit::postRead_() {
    clearIlluminantInfo_();

    // A distance the manager set for its units overrides the distance of each illuminant; -1
    // means that the manager did not set one.
    const f32 manager_dist = mIlluminantDist.ref();

    for (s32 i = 0; i < 8; i++) {
        IlluminantSave& save = mIlluminantSave[i];
        removeObj(&save);

        // Illuminants that the parameters left without an entity name are kept clear.
        if (save.mReferEntity.ref().isEmpty())
            continue;

        IlluminantInfo& info = mIlluminantInfo[i];
        info.mEnable = save.mEnable.ref();
        info.mEntity = mCubeMapMgr->findIlluminantEntity(save.mReferEntity.ref());
        info.mTexture = mCubeMapMgr->findIlluminantTexture(save.mReferTex.ref());
        info.mReferEntity =
            info.mEntity != nullptr ? info.mEntity->mName : sead::SafeString::cEmptyString;
        info.mReferTex =
            info.mTexture != nullptr ? info.mTexture->mName : sead::SafeString::cEmptyString;
        info.mIntensity = save.mIntensity.ref();
        info.mScale = save.mScale.ref();
        info.mColor = save.mColor.ref();
        info.mDistance = manager_dist == -1.0f ? save.mDistance.ref() : mIlluminantDist.ref();
        info.mBlendType = save.mBlendType.ref();
    }

    mIlluminantSave.freeBuffer();
}

void CubeMapMgr::ReservedUnit::rebindIlluminantInfo() {
    for (s32 i = 0; i < 8; i++) {
        IlluminantInfo& info = mIlluminantInfo[i];
        info.mEntity = mCubeMapMgr->findIlluminantEntity(info.mReferEntity);
        info.mTexture = mCubeMapMgr->findIlluminantTexture(info.mReferTex);
    }
}

namespace {

/// The up vector and look direction of one cube map face.
struct CubeMapFace {
    sead::Vector3f mAt;  // 0x0
    sead::Vector3f mUp;  // 0xc
};

struct CubeMapFaceData {
    sead::Matrix34f mBaseMatrix;  // 0x00
    CubeMapFace mFaces[6];        // 0x30
    // Only mMatrix is read by the decompiled code so far; the base matrix and the face directions
    // are taken from the original's static data but are not exercised yet.
    sead::Matrix33f mMatrix[6];  // 0xc0
};

/// The projection the cube map capture camera is set up with. The faces are square and the camera
/// is placed in the middle of the cube map, so a 90 degree field of view is enough for a face.
sead::PerspectiveProjection sCubeMapProjection(1.0f, 10000.0f, 1.5707964f, 1.0f);

CubeMapFaceData sCubeMapFaceData = {
    sead::Matrix34f(2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f),
    {
        {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},
        {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}},
        {{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
    },
    {
        sead::Matrix33f(0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f),
        sead::Matrix33f(0.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f),
        sead::Matrix33f(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f),
        sead::Matrix33f(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f),
        sead::Matrix33f(1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f),
        sead::Matrix33f(-1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, -1.0f),
    },
};

const sead::Color4f sCubeMapClearColor(0.0f, 0.0f, 0.0f, 1.0f);

/// The argument the game's filter callback is handed. The callback may perform the conversion
/// itself and clear alloc, in which case the agent leaves the work to it.
struct FilterArg {
    CubeMap* cube_map;  // 0x0
    bool alloc;         // 0x8
};

/// The argument the game's face callback is handed: the render buffer of the face that was just
/// rendered and the index of that face.
struct FaceArg {
    agl::RenderBuffer* render_buffer;  // 0x0
    u32 face_index;                    // 0x8
};

}  // namespace

// NON_MATCHING: the logic is identical; the compiler orders the two independent near/far stores
// before the aspect store the other way round.
void CubeMapMgr::getCubeMapProjection(sead::PerspectiveProjection* projection, f32 near, f32 far) {
    *projection = sCubeMapProjection;
    projection->setNear(near);
    projection->setFar(far);
    projection->setAspect(1.0f);
}

// NON_MATCHING: the logic is identical; only the register allocation and the order in which the
// matrix rows are loaded differ.
void CubeMapMgr::getCubeMapCamera(sead::DirectCamera* camera, u32 index,
                                  const sead::Vector3f& position) {
    const sead::Matrix33f& rotation = sCubeMapFaceData.mMatrix[index];
    camera->setMatrix(
        sead::Matrix34f(rotation.m[0][0], rotation.m[0][1], rotation.m[0][2],
                        -(rotation.m[0][0] * position.x + rotation.m[0][1] * position.y +
                          rotation.m[0][2] * position.z),
                        rotation.m[1][0], rotation.m[1][1], rotation.m[1][2],
                        -(rotation.m[1][0] * position.x + rotation.m[1][1] * position.y +
                          rotation.m[1][2] * position.z),
                        rotation.m[2][0], rotation.m[2][1], rotation.m[2][2],
                        -(rotation.m[2][0] * position.x + rotation.m[2][1] * position.y +
                          rotation.m[2][2] * position.z)));
    camera->updateViewMatrix();
}

// NON_MATCHING: the logic is identical; only the order of two independent field stores differs.
CubeMapMgr::UpdateAgent::UpdateAgent()
    : mCreatorUnit(nullptr), mFilterUnit(nullptr), mReservedUnit(nullptr), mRenderMode(3),
      mFilterTexture(nullptr), mPosition(sead::Vector3f::zero), mNear(0.1f), mFar(10000.0f),
      mFaceIndex(0), mAppliedFaceIndex(0xffffffffu), _19c(0), mHasBackend(true), mFinished(false),
      mCubeMapMgr(nullptr) {}

CubeMapMgr::UpdateAgent::~UpdateAgent() {}

// NON_MATCHING: the logic is identical; only the order and pairing of the independent field stores
// differ.
void CubeMapMgr::UpdateAgent::terminate() {
    if (!mReservedUnit->mUpdateRequestNode.isLinked() &&
        mReservedUnit->mRemainingRepetitionNum == 0) {
        mReservedUnit->mFlags |= 1;
    }

    mAppliedFaceIndex = 0xffffffffu;
    mCubeMapMgr = nullptr;
    mFaceIndex = 0;
    mCreatorUnit = nullptr;
    mRenderMode = 3;
    mFilterUnit = nullptr;
    mReservedUnit = nullptr;
    mFinished = false;
    mPosition = sead::Vector3f::zero;
    mNear = 0.0f;
    mFar = 0.0f;
}

agl::RenderBuffer* CubeMapMgr::UpdateAgent::getRenderBufferPtr() const {
    return &mCreatorUnit->mCubeMap->mRenderBuffer;
}

// NON_MATCHING: the logic is identical; the two inlined projection and camera helpers set their
// arguments up and schedule the field loads in a different order.
void CubeMapMgr::UpdateAgent::update() {
    CubeMapMgr::getCubeMapProjection(&mProjection, mNear, mFar);
    CubeMapMgr::getCubeMapCamera(&mCamera, mFaceIndex, mPosition);
    mAppliedFaceIndex = mFaceIndex;
}

// NON_MATCHING: the logic is identical, including every call and allocation; only the stack frame
// and register allocation differ.
void CubeMapMgr::UpdateAgent::begin(agl::DrawContext* draw_context, u32 mip_level) {
    if (mFaceIndex == 0) {
        const agl::TextureData& cube_map_texture =
            mReservedUnit->mCubeMap->mTextureSampler.getTextureData();
        if (!cube_map_texture.isCompressedFormat() && (mCubeMapMgr->mRenderFlags2 & 0x40) != 0 &&
            mReservedUnit->mGaussianRepetitionNum.ref() == 0) {
            mCreatorUnit->reformat(cube_map_texture);
        } else {
            agl::TextureData* texture = nullptr;
            switch (mRenderMode) {
            case 0:
                texture = utl::DynamicTextureAllocator::instance()->allocCube(
                    draw_context, "cubemap_render_mem1", mCubeMapMgr->mCubeMapRenderFormat,
                    sead::Mathi::max(
                        static_cast<u32>(
                            mReservedUnit->mCubeMap->mTextureSampler.getTextureData().getWidth()),
                        1u),
                    1, nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);
                mFilterTexture = texture;
                break;
            case 1:
                texture = utl::DynamicTextureAllocator::instance()->allocCube(
                    draw_context, "cubemap_render_mem2", mCubeMapMgr->mCubeMapRenderFormat,
                    sead::Mathi::max(
                        static_cast<u32>(
                            mReservedUnit->mCubeMap->mTextureSampler.getTextureData().getWidth()),
                        1u),
                    1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true,
                    false);
                mFilterTexture = texture;
                break;
            case 2:
                texture = utl::DynamicTextureAllocator::instance()->allocCubeWithoutContext(
                    draw_context, "cubemap_render_mem1woC", mCubeMapMgr->mCubeMapRenderFormat,
                    sead::Mathi::max(
                        static_cast<u32>(
                            mReservedUnit->mCubeMap->mTextureSampler.getTextureData().getWidth()),
                        1u),
                    1, nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);
                mFilterTexture = texture;
                break;
            case 3:
                texture = utl::DynamicTextureAllocator::instance()->allocCubeWithoutContext(
                    draw_context, "cubemap_render_mem2woC", mCubeMapMgr->mCubeMapRenderFormat,
                    sead::Mathi::max(
                        static_cast<u32>(
                            mReservedUnit->mCubeMap->mTextureSampler.getTextureData().getWidth()),
                        1u),
                    1, nullptr, static_cast<utl::DynamicTextureAllocator::AllocateType>(1), true,
                    false);
                mFilterTexture = texture;
                break;
            default:
                texture = mFilterTexture;
                break;
            }
            mCreatorUnit->reformat(*texture);
        }

        if (mReservedUnit->mRenderingRepetitionNum.ref() ==
                mReservedUnit->mRemainingRepetitionNum &&
            (mReservedUnit->mFlags & 2) != 0) {
            if (cube_map_texture.isCompressedFormat()) {
                utl::PrimitiveTexture::instance()
                    ->getTextureSampler(2)
                    ->getTextureData()
                    .compressToForce(
                        draw_context, &mReservedUnit->mCubeMap->mTextureSampler.getTextureData(), 6,
                        mReservedUnit->mCubeMap->mTextureSampler.getTextureData().getMipLevelNum(),
                        mCubeMapMgr->mCubeMapArraySupported != 0 ?
                            mReservedUnit->mCubeMapArrayIndex * 6 :
                            0,
                        0, 0, 0);
            } else {
                mReservedUnit->mCubeMap->clear(
                    draw_context,
                    mCubeMapMgr->mCubeMapArraySupported != 0 ?
                        static_cast<u32>(mReservedUnit->mCubeMapArrayIndex) :
                        0,
                    sCubeMapClearColor);
            }
        }
    }

    if (mAppliedFaceIndex != mFaceIndex)
        update();

    CubeMap* cube_map = mCreatorUnit->mCubeMap;
    cube_map->begin(draw_context, (mCubeMapMgr->mRenderFlags & 1) != 0, true);
    if (mFilterTexture == nullptr && mCubeMapMgr->mCubeMapArraySupported != 0) {
        cube_map->preDraw(draw_context, mReservedUnit->mCubeMapArrayIndex, mFaceIndex, mip_level);
    } else {
        cube_map->preDraw(draw_context, mFaceIndex, mip_level);
    }
    mViewport.setByFrameBuffer(cube_map->mRenderBuffer);
    mViewport.apply(draw_context, cube_map->mRenderBuffer);
}

void CubeMapMgr::UpdateAgent::end(agl::DrawContext* draw_context) {
    CubeMap* cube_map = mCreatorUnit->mCubeMap;

    CubeMapMgr::Callback* callback = mCubeMapMgr->mFaceCallback;
    if (callback != nullptr) {
        FaceArg face_arg;
        face_arg.render_buffer = &cube_map->mRenderBuffer;
        face_arg.face_index = mFaceIndex;
        callback->invoke(draw_context, &face_arg);
    }

    cube_map->postDraw(draw_context, true);
    cube_map->end(draw_context);

    if (!mReservedUnit->mReservedNode.isLinked()) {
        mFinished = true;
        return;
    }

    mFaceIndex = mFaceIndex + 1;
    if (mFaceIndex < 6)
        return;

    if (mHasBackend)
        backend(draw_context);
}

// NON_MATCHING: the logic is identical, including every call and allocation; only the register
// allocation and instruction scheduling differ.
void CubeMapMgr::UpdateAgent::backend(agl::DrawContext* draw_context) {
    if (!mReservedUnit->mReservedNode.isLinked())
        return;

    CubeMapMgr::Callback* callback = mCubeMapMgr->mFilterCallback;
    FilterArg arg;
    arg.cube_map = mCreatorUnit->mCubeMap;
    arg.alloc = true;
    if (callback != nullptr)
        callback->invoke(draw_context, &arg);

    if (arg.alloc) {
        const agl::TextureData& cube_map_texture =
            mReservedUnit->mCubeMap->mTextureSampler.getTextureData();
        const agl::TextureData* texture;
        bool allocated;
        bool do_mip;
        if (!cube_map_texture.isCompressedFormat() && (mCubeMapMgr->mRenderFlags2 & 0x40) != 0) {
            texture = &cube_map_texture;
            allocated = false;
            do_mip = mFilterTexture != nullptr;
        } else {
            texture = utl::DynamicTextureAllocator::instance()->allocCube(
                draw_context, "cubemap_filter", mCubeMapMgr->mCubeMapFilterFormat,
                sead::Mathi::max(
                    static_cast<u32>(
                        mCreatorUnit->mCubeMap->mTextureSampler.getTextureData().getWidth()),
                    1u),
                0xe, nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);
            allocated = true;
            do_mip = true;
        }
        mFilterUnit->reformat(*texture);

        const u32 array_index =
            mFilterTexture == nullptr && mCubeMapMgr->mCubeMapArraySupported != 0 ?
                static_cast<u32>(mReservedUnit->mCubeMapArrayIndex) :
                0;
        if (do_mip) {
            f32 lod;
            u32 mip;
            if (mReservedUnit->mGaussianRepetitionNum.ref() != 0) {
                lod = static_cast<f32>(mReservedUnit->mGaussianRepetitionNum.ref()) * 0.3f + 0.7f;
                mip = static_cast<u32>(mReservedUnit->mGaussianRepetitionNum.ref());
            } else if (mCubeMapMgr->mCubeMapFilterLodIsMip != 0) {
                lod = 0.0f;
                mip = 0;
            } else {
                lod = 1.0f;
                mip = static_cast<u32>(mCubeMapMgr->mCubeMapFilterLod);
            }
            mFilterUnit->mCubeMap->renderToMipMap(
                draw_context, mCreatorUnit->mCubeMap->mTextureSampler, 0, 0, mip, lod);
        }

        // A maximum mip level of 0xffffffff leaves the clamp to the mip level count of the cube
        // map to generateMipMap().
        mFilterUnit->generateMipMap(draw_context, array_index, 1, 0xffffffffu);

        const u32 mip_num =
            mFilterUnit->mCubeMap->mTextureSampler.getTextureData().getMipLevelNum();
        const u32 mip_limit = sead::Mathi::max(mCubeMapMgr->mCubeMapMipLevelNum, 1u);
        if (mip_limit < mip_num) {
            mFilterUnit->mCubeMap->begin(draw_context, false, true);
            for (u32 mip = mip_num - 2; mip + 1 >= mip_limit; mip--)
                mFilterUnit->mCubeMap->renderIrradiance(draw_context, array_index, mip, mip + 1);
            mFilterUnit->mCubeMap->end(draw_context);
        }

        CubeMapMgr::Unit* encode_unit;
        if (cube_map_texture.isCompressedFormat()) {
            encode_unit = mFilterUnit;
        } else {
            encode_unit = mReservedUnit;
        }
        CubeMap* encode_cube_map = encode_unit->mCubeMap;

        if ((mCubeMapMgr->mRenderFlags & 0x40000000) == 0) {
            u32 slice;
            if (cube_map_texture.isCompressedFormat() || mCubeMapMgr->mCubeMapArraySupported == 0) {
                slice = 0;
            } else {
                slice = static_cast<u32>(mReservedUnit->mCubeMapArrayIndex);
            }
            mFilterUnit->encodeHDR(draw_context, encode_cube_map, slice, mReservedUnit);
        }

        if ((mCubeMapMgr->mRenderFlags & 0x20000000) != 0 && !mReservedUnit->mFileName.isEmpty()) {
            encode_unit->outputFile(draw_context, mReservedUnit->mFileName,
                                    mReservedUnit->mHDREncodeType, true);
        }

        if (cube_map_texture.isCompressedFormat()) {
            const agl::TextureData* mip_source;
            if (mFilterUnit->mCubeMap->mTextureSampler.getTextureData().getMipLevelNum() <
                mReservedUnit->mCubeMap->mTextureSampler.getTextureData().getMipLevelNum()) {
                mip_source = &mFilterUnit->mCubeMap->mTextureSampler.getTextureData();
            } else {
                mip_source = &cube_map_texture;
            }
            mFilterUnit->mCubeMap->mTextureSampler.getTextureData().compressToForce(
                draw_context, &cube_map_texture, 6, mip_source->getMipLevelNum(),
                mCubeMapMgr->mCubeMapArraySupported != 0 ? mReservedUnit->mCubeMapArrayIndex * 6 :
                                                           0,
                0, 0, 0);
        }

        if (allocated)
            utl::DynamicTextureAllocator::instance()->free(texture);
    }

    if (mFilterTexture != nullptr) {
        if (mRenderMode == 0 || mRenderMode == 1 || mRenderMode == 2 || mRenderMode == 3)
            utl::DynamicTextureAllocator::instance()->free(mFilterTexture);
        mFilterTexture = nullptr;
    }

    mReservedUnit->mRemainingRepetitionNum -= 1;
    mFinished = true;
}

// NON_MATCHING: the logic is identical; only the register allocation of the two square roots and
// the point at which the rows of the projection matrix are loaded differ.
void CubeMapMgr::drawIlluminant(agl::DrawContext* draw_context, const ReservedUnit* unit,
                                const sead::Projection* projection,
                                const sead::Camera* camera) const {
    const f32 aspect = calcProjectionAspect(projection->getProjectionMatrix());

    u32 index = 0xffffffffu;
    unit->drawIlluminant(draw_context, projection->getProjectionMatrix(), camera->getMatrix(),
                         aspect, &index);
}

// NON_MATCHING: the logic is identical; the original keeps the shader program range check because
// it does not fold the branch of the null result, and its matrix multiplication and local
// variables are allocated to the stack and the registers differently.
void CubeMapMgr::drawDebug(agl::DrawContext* draw_context, const agl::RenderBuffer* render_buffer,
                           const sead::Projection* projection, const sead::Camera* camera,
                           bool draw_name) const {
    if (mCubeMapNum == 0)
        return;

    ShaderProgram* program =
        detail::ShaderHolder::instance()->getShaderProgram(cDebugCubeMapProgramIndex);
    s32 variation_index = 0;
    if (mCubeMapArraySupported)
        variation_index = program->getVariationMacros()[0].mVariationNum;
    program = program->getVariation(variation_index + mHDREncodeType);

    agl::TextureSampler sampler;
    sead::GraphicsContext graphics_context;
    sead::Viewport viewport(*render_buffer);

    sead::Matrix44f projection_view;
    projection_view.setMul(projection->getProjectionMatrix(), camera->getMatrix());

    sead::Vector3f camera_position;
    camera->getWorldPosByMatrix(&camera_position);

    const f32 aspect = calcProjectionAspect(projection_view);

    for (auto& unit : mReservedUnits) {
        if ((unit.mFlags & 0x60) == 0)
            continue;

        render_buffer->bind(draw_context);
        viewport.apply(draw_context, *render_buffer);
        graphics_context.setBlendEnable(0, false);
        graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_BACK));
        graphics_context.apply(draw_context);

        program->activate(draw_context, true);
        sampler.applyTextureData(unit.mConvertTexture);
        sampler.activate(draw_context, program->getSamplerLocation(1), -1, false);

        UniformLocation* uniform = program->getUniform(0);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 16, &projection_view);

        uniform = program->getUniform(2);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 3, &camera_position);

        const f32 dynamic_range = (mRenderFlags & 0x40000000) != 0 ? 1.0f : mHdrCoeff;
        uniform = program->getUniform(5);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &dynamic_range);

        const f32 decode_power = (mRenderFlags & 0x40000000) != 0 ? 1.0f : mHdrCoeffMax;
        uniform = program->getUniform(6);
        if (uniform->isValid())
            uniform->setUniformNVN(draw_context, 1, &decode_power);

        mDebugAttribute.activate(draw_context);
        unit.drawDebugSphere(draw_context);

        if ((unit.mFlags & 0x20) != 0) {
            u32 index = 0xffffffffu;
            unit.drawIlluminant(draw_context, projection->getProjectionMatrix(),
                                camera->getMatrix(), aspect, &index);
        }

        // Nothing of the unit's debug name is drawn; the name string is only terminated.
        if (draw_name && !mCubeMapArraySupported && (unit.mFlags & 0x10) != 0)
            unit.mName.ref().cstr();
    }
}

// NON_MATCHING: the logic is identical; the original materialises the unit's enabled flag as a
// boolean before comparing it with the state of its list node.
void CubeMapMgr::postRead_() {
    // Cancel all pending update requests.
    mUpdateRequestMutex.lock();
    for (auto& unit : mUpdateRequestList.robustRange())
        mUpdateRequestList.erase(&unit);
    mUpdateRequestMutex.unlock();

    if (mCubeMapSize == 0) {
        // There is no cube map image, so no unit can be reserved.
        mReservedUnitsMutex.lock();
        for (auto& unit : mReservedUnits.robustRange())
            free(&unit);
        mReservedUnitsMutex.unlock();
    } else if (mCubeMapNum != 0) {
        for (u32 i = 0; i < mCubeMapNum; i++) {
            ReservedUnit& unit = mReservedUnitBuffer[i];
            const bool enable = unit.mEnable.ref();
            if (enable == unit.mReservedNode.isLinked())
                continue;

            if (enable) {
                mReservedUnitsMutex.lock();
                mReservedUnits.pushBack(&unit);
                mReservedUnitNum++;
                mReservedUnitsMutex.unlock();
                unit.reformat(mCubeMapFormat, mCubeMapSize, mCubeMapImageMipLevelNum);
            } else {
                free(&unit);
            }
        }
    }

    updateValidateInfo(true);
}

// NON_MATCHING: the logic is identical; the original counts the reserved units by walking the
// reserved unit list, while the size of the list is read here, and it keeps the pointer to the
// unit of the cube map buffer across the name formatting call.
void CubeMapMgr::updateValidateInfo(bool validate) {
    if (mCubeMapNum == 0)
        return;

    if (mCubeMapArraySupported) {
        if (mReservedUnits.size() == 1) {
            mCubeMapArray->initialize(mCubeMapAddr.getVoidAddr(), mCubeMapAddrSize, mCubeMapFormat,
                                      mCubeMapSize, 1, mCubeMapImageMipLevelNum);

            const agl::TextureData& texture_data = mCubeMapArray->mTextureSampler.getTextureData();
            const s32 min_slice = sead::Mathi::max(texture_data.getMinSlice_(),
                                                   static_cast<s32>(texture_data.getDepth()));
            if (static_cast<u32>(min_slice) <= 6 && !validate)
                return;
        } else {
            mCubeMapArray->initialize(mCubeMapAddr.getVoidAddr(), mCubeMapAddrSize, mCubeMapFormat,
                                      mCubeMapSize, mCubeMapNum, mCubeMapImageMipLevelNum);
            if (!validate)
                return;
        }
    } else if (!validate) {
        return;
    }

    for (u32 i = 0; i < mCubeMapNum; i++) {
        mReservedUnitBuffer[i].mUnitIndex = -1;
        mReservedUnitBuffer[i].mCubeMapArrayIndex = -1;
        removeList(&mReservedUnitBuffer[i]);
    }

    s32 index = 0;
    if (mCubeMapArraySupported) {
        for (auto& unit : mReservedUnits) {
            unit.mUnitIndex = index;
            unit.mCubeMapArrayIndex = index;
            sead::FormatFixedSafeString<32> name("cubemap_unit_%d", index);
            addList(&unit, name);
            index++;
        }

        for (u32 i = 0; i < mCubeMapNum; i++) {
            if (mReservedUnitBuffer[i].mUnitIndex != -1)
                continue;

            mReservedUnitBuffer[i].mUnitIndex = index;
            mReservedUnitBuffer[i].mCubeMapArrayIndex = index;
            sead::FormatFixedSafeString<32> name("cubemap_unit_%d",
                                                 mReservedUnitBuffer[i].mUnitIndex);
            addList(&mReservedUnitBuffer[i], name);
            index++;
        }
    } else {
        for (auto& unit : mReservedUnits) {
            unit.mUnitIndex = index;
            unit.mCubeMapArrayIndex = 0;
            sead::FormatFixedSafeString<32> name("cubemap_unit_%d", index);
            addList(&unit, name);
            index++;
        }

        for (u32 i = 0; i < mCubeMapNum; i++) {
            if (mReservedUnitBuffer[i].mUnitIndex != -1)
                continue;

            mReservedUnitBuffer[i].mUnitIndex = index;
            mReservedUnitBuffer[i].mCubeMapArrayIndex = 0;
            sead::FormatFixedSafeString<32> name("cubemap_unit_%d",
                                                 mReservedUnitBuffer[i].mUnitIndex);
            addList(&mReservedUnitBuffer[i], name);
            index++;
        }
    }
}

CubeMapMgr::CreatorUnit::~CreatorUnit() {
    // The unit converts into the cube map it was given and releases it when it is destroyed.
    mCubeMapIsOwned = true;
}

void CubeMapMgr::CreatorUnit::generateMipMap(agl::DrawContext* draw_context,
                                             u32 cube_map_array_index, u32 mip_level,
                                             u32 mip_level_num) {
    // The blur amount of a mip level is the level itself scaled down to at most one.
    f32 lod_scale = 1.0f;
    if (mCubeMapMgr->mCubeMapFilterLodIsMip != 0)
        lod_scale = 1.0f / static_cast<f32>(mCubeMapMgr->mCubeMapFilterLodIsMip);

    const u32 end_mip_level = sead::Mathu::min(
        static_cast<u32>(mCubeMap->mTextureSampler.getTextureData().getMipLevelNum()),
        mip_level_num);
    mCubeMap->begin(draw_context, false, true);

    for (u32 level = mip_level; level < end_mip_level; level++) {
        // The blur is repeated as often as the LOD bias and the scaled level raised to the
        // configured power add up to.
        f32 blur_amount = lod_scale * static_cast<f32>(level);
        const u32 blur_iteration_num = static_cast<u32>(
            mCubeMapMgr->mCubeMapFilterLod +
            sead::Mathf::pow(static_cast<f32>(level) * mCubeMapMgr->mCubeMapFilterMipScale,
                             mCubeMapMgr->mCubeMapFilterMipPower));
        if (blur_amount > 1.0f)
            blur_amount = 1.0f;

        mCubeMap->generateMipMapArray(draw_context, cube_map_array_index, level, level + 1,
                                      blur_iteration_num, blur_amount, true);
    }

    mCubeMap->end(draw_context);
}

// NON_MATCHING: the logic and every call, allocation and uniform are identical; the compiler
// spills the loop's temporaries to different stack slots (a frame 0x10 larger) and schedules a few
// independent stores and loads differently.
void CubeMapMgr::CreatorUnit::encodeHDR(agl::DrawContext* draw_context, CubeMap* cube_map,
                                        u32 cube_map_array_index, ReservedUnit* unit) {
    sead::GraphicsContext graphics_context;
    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context.setCullingMode(static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE));

    if (unit->mHDREncodeType != CubeMapMgr::cHDREncodeType_Unorm8) {
        // The dynamic range of the cube map is the average of its head element, which is
        // extracted face by face and convolved into the conversion texture of the unit.
        const u32 size =
            sead::Mathu::max(mCubeMap->mTextureSampler.getTextureData().getWidth(), 1u);
        agl::TextureData* elem = utl::DynamicTextureAllocator::instance()->allocArray(
            draw_context, "temp_elem", TextureFormat::cTextureFormat_R16_float, size, size, 6, 1,
            nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);
        mScratchSampler.applyTextureData(*elem);
        graphics_context.apply(draw_context);
        extractHeadElement(draw_context, elem, mCubeMap->mTextureSampler, 0, false, false);
        convolveHeadElement(draw_context, &unit->mConvertTexture, mScratchSampler, false);
        utl::DynamicTextureAllocator::instance()->free(elem);
        mFilterSampler.applyTextureData(unit->mConvertTexture);
    }

    cube_map->begin(draw_context, false, true);

    RenderBuffer& render_buffer = cube_map->mRenderBuffer;
    const u32 mip_level_num = cube_map->mTextureSampler.getTextureData().getMipLevelNum();
    for (u32 mip_level = 0; mip_level < mip_level_num; mip_level++) {
        const s32 size =
            sead::Mathi::max(mCubeMap->mTextureSampler.getTextureData().getWidth() >> mip_level, 1);
        agl::TextureData* texture = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "tex_temp2d", TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm, size, size,
            1, nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);

        agl::RenderTargetColor render_target;
        render_target.applyTextureData(*texture, 0, 0);
        mSampler.applyTextureData(*texture);

        for (u32 face = 0; face < 6; face++) {
            const f32 width = sead::Mathu::max(static_cast<u32>(render_target.getWidth()), 1u);
            const u32 height = sead::Mathi::max(render_target.getMinHeight_(),
                                                static_cast<s32>(render_target.getHeight()));
            const f32 height_f = static_cast<f32>(height);

            render_buffer.setRenderTargetColorNullAll();
            render_buffer.setRenderTargetDepth(nullptr);
            render_buffer.setPhysicalArea(
                sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width, height_f)));
            render_buffer.setVirtualSize(sead::Vector2f(width, height_f));
            render_buffer.setRenderTargetColor(0, &render_target);
            render_buffer.bind(draw_context);

            // The face is converted into the temporary 2D texture first, so the encoding shader
            // has a 2D render target to write to.
            {
                sead::Viewport viewport(render_buffer);
                viewport.apply(draw_context, render_buffer);
                graphics_context.apply(draw_context);

                if (unit->mHDREncodeType == CubeMapMgr::cHDREncodeType_Unorm8) {
                    utl::DevTools::drawTextureCubeMap(
                        draw_context, mCubeMap->mTextureSampler, sCubeMapFaceData.mBaseMatrix,
                        sead::Matrix44f::ident, static_cast<agl::CubeMapFace>(face),
                        static_cast<f32>(mip_level));
                } else {
                    ShaderProgram* program =
                        detail::ShaderHolder::instance()
                            ->getShaderProgram(cCubeMapHDREncodeProgramIndex)
                            ->getVariation(static_cast<s32>(unit->mHDREncodeType) - 1);
                    program->activate(draw_context, true);
                    mCubeMap->mTextureSampler.activate(draw_context, program->getSamplerLocation(0),
                                                       -1, false);
                    mFilterSampler.activate(draw_context, program->getSamplerLocation(1), -1,
                                            false);

                    UniformLocation* uniform = program->getUniform(0);
                    if (uniform->isValid()) {
                        const f32 lod_bias = 0.0f;
                        uniform->setUniformNVN(draw_context, 1, &lod_bias);
                    }

                    uniform = program->getUniform(2);
                    if (uniform->isValid()) {
                        const u32 face_index = face;
                        uniform->setUniformNVN(draw_context, 1, &face_index);
                    }

                    uniform = program->getUniform(1);
                    if (uniform->isValid()) {
                        const f32 level = static_cast<f32>(mip_level);
                        uniform->setUniformNVN(draw_context, 1, &level);
                    }

                    uniform = program->getUniform(4);
                    if (uniform->isValid()) {
                        const f32 size_f = static_cast<f32>(size);
                        uniform->setUniformNVN(draw_context, 1, &size_f);
                    }

                    uniform = program->getUniform(5);
                    if (uniform->isValid()) {
                        const f32 dynamic_range = unit->mHdrCoeff;
                        uniform->setUniformNVN(draw_context, 1, &dynamic_range);
                    }

                    uniform = program->getUniform(6);
                    if (uniform->isValid()) {
                        const f32 decode_power = unit->mHdrCoeffMax;
                        uniform->setUniformNVN(draw_context, 1, &decode_power);
                    }

                    utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(
                        draw_context);
                    drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                                      utl::PrimitiveShape::DrawType::Solid));
                }
            }

            render_target.invalidateGPUCache(draw_context);
            cube_map->preDraw(draw_context, cube_map_array_index, face, mip_level);

            // The converted 2D texture is then drawn into the face of the cube map.
            {
                sead::Viewport viewport(render_buffer);
                viewport.apply(draw_context, render_buffer);
                graphics_context.apply(draw_context);

                if (unit->mColorCorrection.mEnable.ref() &&
                    unit->mColorCorrection.mProgramSamplerNum != 0) {
                    unit->mColorCorrection.drawMap(draw_context);
                    unit->mColorCorrection.draw(draw_context, 0, render_buffer,
                                                mSampler.getTextureData());
                } else {
                    utl::DevTools::drawTexture(draw_context, mSampler, sCubeMapFaceData.mBaseMatrix,
                                               sead::Matrix44f::ident, sead::Color4f::cWhite);
                }
            }

            cube_map->postDraw(draw_context, false);
            render_buffer.setRenderTargetColorNullAll();
            render_buffer.setRenderTargetDepth(nullptr);
        }

        utl::DynamicTextureAllocator::instance()->free(texture);
    }

    cube_map->end(draw_context);
}

void CubeMapMgr::CreatorUnit::extractHeadElement(agl::DrawContext* draw_context,
                                                 agl::TextureData* dst, const TextureSampler& src,
                                                 u32 mip_level, bool cube_map_array, bool decode) {
    RenderBuffer& render_buffer = mCubeMap->mRenderBuffer;

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cCubeMapHeadExtractProgramIndex)
                                 ->getVariation((cube_map_array ? 4 : 0) + (decode ? 2 : 0));

    const u32 size = sead::Mathi::max(src.getTextureData().getWidth() >> mip_level, 1);

    agl::RenderTargetColor render_target;
    render_target.applyTextureData(*dst, 0, 0);

    for (u32 face = 0; face < 6; face++) {
        // Each face of the cube map is drawn into its own array slice of the texture.
        render_target.setArraySlice(face);

        const f32 width = sead::Mathu::max(static_cast<u32>(render_target.getWidth()), 1u);
        const u32 height = sead::Mathi::max(render_target.getMinHeight_(),
                                            static_cast<s32>(render_target.getHeight()));
        const f32 height_f = static_cast<f32>(height);

        render_buffer.setRenderTargetColorNullAll();
        render_buffer.setRenderTargetDepth(nullptr);
        render_buffer.setPhysicalArea(
            sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width, height_f)));
        render_buffer.setVirtualSize(sead::Vector2f(width, height_f));
        render_buffer.setRenderTargetColor(0, &render_target);
        render_buffer.bind(draw_context);

        {
            sead::Viewport viewport(render_buffer);
            viewport.apply(draw_context, render_buffer);
        }

        program->activate(draw_context, true);
        src.activate(draw_context, program->getSamplerLocation(0), -1, false);

        {
            UniformLocation* uniform = program->getUniform(0);
            const f32 lod_bias = 0.0f;
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &lod_bias);
        }

        {
            UniformLocation* uniform = program->getUniform(2);
            const u32 face_index = face;
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &face_index);
        }

        {
            UniformLocation* uniform = program->getUniform(1);
            const f32 level = static_cast<f32>(mip_level);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &level);
        }

        {
            UniformLocation* uniform = program->getUniform(4);
            const f32 size_f = static_cast<f32>(size);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &size_f);
        }

        utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));

        render_target.invalidateGPUCache(draw_context);
        render_buffer.setRenderTargetColorNullAll();
        render_buffer.setRenderTargetDepth(nullptr);
    }
}

// NON_MATCHING: the logic and every call, allocation and uniform are identical; the compiler
// places the temporary the uniform values are read from next to instead of inside the viewport's
// stack slot (a frame 0x10 larger), keeps the shader holder singleton in a register instead of
// reloading its address, and schedules a few independent stores differently.
void CubeMapMgr::CreatorUnit::convolveHeadElement(agl::DrawContext* draw_context,
                                                  agl::TextureData* dst, const TextureSampler& src,
                                                  bool cube_map_array) {
    RenderBuffer& render_buffer = mCubeMap->mRenderBuffer;

    const u32 size = sead::Mathu::max(src.getTextureData().getWidth(), 1u);
    u32 cur_size = (size + 3) >> 2;

    ShaderProgram* program = detail::ShaderHolder::instance()
                                 ->getShaderProgram(cCubeMapHeadConvoluteFirstProgramIndex)
                                 ->getVariation(cube_map_array ? 1 : 0);

    agl::TextureData* src_texture = dst;
    if (cur_size != 1) {
        src_texture = utl::DynamicTextureAllocator::instance()->alloc(
            draw_context, "cubemap_max_conv", TextureFormat::cTextureFormat_R16_float, cur_size,
            cur_size, 1, nullptr, utl::DynamicTextureAllocator::AllocateType(), true, false);
    }

    {
        agl::RenderTargetColor render_target;
        render_target.applyTextureData(*src_texture, 0, 0);

        const f32 width = sead::Mathu::max(static_cast<u32>(render_target.getWidth()), 1u);
        const u32 height = sead::Mathi::max(render_target.getMinHeight_(),
                                            static_cast<s32>(render_target.getHeight()));
        const f32 height_f = static_cast<f32>(height);

        render_buffer.setRenderTargetColorNullAll();
        render_buffer.setRenderTargetDepth(nullptr);
        render_buffer.setPhysicalArea(
            sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width, height_f)));
        render_buffer.setVirtualSize(sead::Vector2f(width, height_f));
        render_buffer.setRenderTargetColor(0, &render_target);
        render_buffer.bind(draw_context);

        sead::Viewport viewport(render_buffer);
        viewport.apply(draw_context, render_buffer);

        program->activate(draw_context, true);
        src.activate(draw_context, program->getSamplerLocation(0), -1, false);

        {
            const f32 lod_bias = 0.0f;
            UniformLocation* uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &lod_bias);

            const f32 size_f = static_cast<f32>(size);
            uniform = program->getUniform(1);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &size_f);
        }

        utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
        drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                          utl::PrimitiveShape::DrawType::Solid));

        render_target.invalidateGPUCache(draw_context);
        render_buffer.setRenderTargetColorNullAll();
        render_buffer.setRenderTargetDepth(nullptr);
    }

    if (cur_size == 1)
        return;

    program = detail::ShaderHolder::instance()
                  ->getShaderProgram(cCubeMapHeadConvoluteOtherProgramIndex)
                  ->getVariation(cube_map_array ? 1 : 0);

    do {
        const u32 next_size = (cur_size + 3) >> 2;
        agl::TextureData* texture = dst;
        if (next_size != 1) {
            texture = utl::DynamicTextureAllocator::instance()->alloc(
                draw_context, "cubemap_max_conv", TextureFormat::cTextureFormat_R16_float,
                next_size, next_size, 1, nullptr, utl::DynamicTextureAllocator::AllocateType(),
                true, false);
        }

        {
            agl::RenderTargetColor render_target;
            render_target.applyTextureData(*texture, 0, 0);

            const f32 width = sead::Mathu::max(static_cast<u32>(render_target.getWidth()), 1u);
            const u32 height = sead::Mathi::max(render_target.getMinHeight_(),
                                                static_cast<s32>(render_target.getHeight()));
            const f32 height_f = static_cast<f32>(height);

            render_buffer.setRenderTargetColorNullAll();
            render_buffer.setRenderTargetDepth(nullptr);
            render_buffer.setPhysicalArea(
                sead::BoundBox2f(sead::Vector2f(0.0f, 0.0f), sead::Vector2f(width, height_f)));
            render_buffer.setVirtualSize(sead::Vector2f(width, height_f));
            render_buffer.setRenderTargetColor(0, &render_target);
            render_buffer.bind(draw_context);

            sead::Viewport viewport(render_buffer);
            viewport.apply(draw_context, render_buffer);

            program->activate(draw_context, true);
            mSampler.applyTextureData(*src_texture);
            program->validate_();
            mSampler.activate(draw_context, program->getSamplerLocation(0), -1, false);

            f32 lod_bias = 0.0f;
            UniformLocation* uniform = program->getUniform(0);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &lod_bias);

            f32 size_f = static_cast<f32>(cur_size);
            uniform = program->getUniform(1);
            if (uniform->isValid())
                uniform->setUniformNVN(draw_context, 1, &size_f);

            utl::VertexAttributeHolder::instance()->getQuadAttribute().activate(draw_context);
            drawIndexStream(draw_context, utl::PrimitiveShape::instance()->getQuadIdxStream(
                                              utl::PrimitiveShape::DrawType::Solid));

            render_target.invalidateGPUCache(draw_context);
        }

        utl::DynamicTextureAllocator::instance()->free(src_texture);
        render_buffer.setRenderTargetColorNullAll();
        render_buffer.setRenderTargetDepth(nullptr);

        cur_size = next_size;
        src_texture = texture;
    } while (cur_size != 1);
}

}  // namespace agl::env
