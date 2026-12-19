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
#include "common/aglGraphicsContextFields.h"
#include "common/aglRenderBuffer.h"
#include "common/aglRenderTarget.h"
#include "common/aglTextureData.h"
#include "common/aglTextureDataSerializer.h"
#include "detail/aglFileIOMgr.h"
#include "detail/aglPrivateResource.h"
#include "driver/aglGraphicsDriverMgr.h"
#include "utility/aglDevTools.h"
#include "utility/aglDynamicTextureAllocator.h"

#include "Game/seadXmlDocument.h"

namespace agl::env {

namespace {

/// The file name suffix of each cube map face, in CubeMapFace order.
const char* const cCubeMapFaceSuffix[] = {
    "+x.tga", "-x.tga", "+y.tga", "-y.tga", "+z.tga", "-z.tga",
};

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
    GraphicsContextFields& graphics_context_fields =
        *reinterpret_cast<GraphicsContextFields*>(&graphics_context);

    draw_context.setCommandBufferTemporary();
    driver::GraphicsDriverMgr::instance()->waitDrawDone(&draw_context);
    draw_context.flushCommandBuffer();

    graphics_context.setDepthTestEnable(false);
    graphics_context.setDepthWriteEnable(false);
    graphics_context.setBlendEnable(0, false);
    graphics_context_fields.mCullingMode = static_cast<sead::Graphics::CullingMode>(NVN_FACE_NONE);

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

}  // namespace agl::env
