#include "detail/aglShaderHolder.h"

#include <basis/seadNew.h>
#include <heap/seadExpHeap.h>
#include <heap/seadHeap.h>
#include <prim/seadSafeString.h>
#include <resource/seadArchiveRes.h>

#include "common/aglResBinaryShaderArchive.h"
#include "common/aglResShaderArchive.h"
#include "common/aglShaderProgram.h"
#include "common/aglShaderProgramArchive.h"
#include "detail/aglShaderProgramInfo.h"
#include "eft/aglefStar.h"
#include "pfx/aglpfxSky.h"

namespace agl::detail {

namespace {

constexpr s32 cNumShaderArchives = 6;
constexpr s32 cNumShaderPrograms = 200;

// The shader archives that are loaded from the application package.
const char* const cShaderArchiveNames[cNumShaderArchives] = {
    "agl_common",         "agl_technique",          "agl_technique_pfx",
    "agl_technique_lght", "agl_technique_lght_lpp", "agl_technique_shdw",
};

// The built-in shader programs, grouped by the archive that contains them.
const ShaderProgramInfo cShaderProgramInfos[cNumShaderPrograms] = {
    {0, "dev_util"},
    {0, "depth_visualize"},
    {0, "texture"},
    {0, "reduce_2"},
    {0, "reduce_4"},
    {0, "reduce_8"},
    {0, "reduce_16"},
    {2, "color_correction"},
    {2, "color_correction_map"},
    {0, "xlu_snap"},
    {0, "image_filter_gaussian"},
    {0, "image_filter_cubic"},
    {0, "image_filter_blur"},
    {0, "texture_mult_color"},
    {0, "red"},
    {0, "green"},
    {0, "blue"},
    {0, "alpha"},
    {0, "depth_raw"},
    {0, "depth_linear"},
    {0, "depth_linear_array"},
    {0, "depth_2d"},
    {0, "depth_2d_array_quad"},
    {0, "depth_2d_min"},
    {0, "depth_2d_array_min"},
    {0, "depth_2d_max"},
    {0, "depth_2d_array_max"},
    {0, "color_2d_array_quad"},
    {0, "color_2d_min"},
    {0, "color_2d_array_min"},
    {0, "color_2d_max"},
    {0, "color_2d_array_max"},
    {0, "uint"},
    {0, "uint_array"},
    {0, "depth_mask"},
    {0, "luminance"},
    {0, "texture_2d_array"},
    {0, "texture_3d"},
    {0, "texture_cube_map"},
    {0, "texture_cube_map_array"},
    {0, "texture_clrmtx_2d"},
    {0, "texture_clrmtx_2d_array"},
    {0, "texture_texcoord"},
    {0, "texture_texcoord_mult_color"},
    {0, "texture_multi_sample_1x"},
    {0, "texture_multi_sample_2x"},
    {0, "texture_multi_sample_4x"},
    {0, "texture_multi_sample_8x"},
    {0, "alpha_modify"},
    {0, "texture_color_drift"},
    {0, "color_quad"},
    {0, "clear_quad"},
    {0, "top_bottom_color"},
    {0, "texture_gamma"},
    {0, "clear"},
    {0, "draw_imm"},
    {0, "draw_fan"},
    {0, "draw_capsule"},
    {0, "frame_buffer_flip_y"},
    {0, "frame_buffer_no_flip"},
    {2, "bloom_mask"},
    {2, "bloom_gaussian"},
    {2, "bloom_compose"},
    {2, "bloom_reduce"},
    {2, "hdr_compose"},
    {2, "dof_near_mask"},
    {2, "dof_mipmap"},
    {2, "dof_depth_mask"},
    {2, "dof_final"},
    {2, "dof_indirect"},
    {2, "dof_vignetting"},
    {2, "dof_expand_reduce"},
    {2, "fxaa"},
    {2, "fxaa_luma"},
    {2, "fxaa_reprojection"},
    {2, "fxaa_debug"},
    {2, "filter_aa_reprojection"},
    {2, "reduce_aa"},
    {2, "smaa_line_detection"},
    {2, "smaa_weight_calculation"},
    {2, "smaa_compose"},
    {2, "smaa_resolve"},
    {2, "smaac_line_detection"},
    {2, "smaac_weight_calculation"},
    {2, "smaac_utility"},
    {3, "lightmap"},
    {3, "lightmap_clear"},
    {3, "local_lightmap"},
    {4, "light_pre_pass_point_light"},
    {4, "light_pre_pass_spot_light"},
    {4, "light_pre_pass_proj_light"},
    {4, "light_pre_pass_dev"},
    {1, "multi_filter_reduce"},
    {1, "multi_filter_expand"},
    {5, "static_depth_shadow"},
    {0, "cubemap_gaussian"},
    {0, "cubemap_head_extract"},
    {0, "cubemap_head_convolute_first"},
    {0, "cubemap_head_convolute_other"},
    {0, "cubemap_hdr_encode"},
    {0, "cubemap_draw_illuminant"},
    {0, "nv12decode"},
    {1, "screen_pick"},
    {0, "debug_cubemap"},
    {5, "depth_shadow_debug"},
    {5, "vsm"},
    {5, "raymarch_depth_shadow"},
    {5, "ssao_ao_buffer"},
    {5, "ssao_blur"},
    {5, "ssao_reduce"},
    {5, "ssao_mask"},
    {5, "alchemy_ao_buffer"},
    {1, "occlusion_query"},
    {1, "occlusion_renderer_clear_buf"},
    {1, "occlusion_renderer"},
    {1, "occluded_effect_lensflare"},
    {0, "texture_compress"},
    {0, "texture_compress_hq"},
    {5, "shadow_mask"},
    {1, "radial_blur"},
    {1, "radial_blur_compose"},
    {3, "ssii"},
    {3, "ssii_ref"},
    {3, "ssii_reduce"},
    {3, "ssii_reduce_g"},
    {3, "ssii_pre_render"},
    {3, "ssii_expand"},
    {3, "ssii_anti_howling"},
    {1, "normal_map"},
    {2, "auto_exposure"},
    {3, "sssss_blur"},
    {3, "sssss_expand_sss"},
    {3, "sssss_reduce"},
    {3, "sssss_merge"},
    {3, "sssss_merge_weight"},
    {2, "glare_filter_seed"},
    {2, "glare_filter_blur"},
    {2, "glare_filter_depth"},
    {2, "glare_filter_clear"},
    {2, "flare_filter_flare"},
    {2, "flare_filter_copy"},
    {3, "planar_reflection"},
    {5, "shadow_pre_pass"},
    {5, "screen_space_self_shadow"},
    {5, "screen_space_self_shadow_create_hiz"},
    {1, "decal_simple"},
    {1, "decal_trail"},
    {1, "decal_texture_drawer"},
    {1, "normal_drawer_post"},
    {0, "debug_primitive"},
    {0, "debug_shape_instanced"},
    {0, "debug_point_instanced"},
    {0, "debug_line_instanced"},
    {0, "debug_triangle_instanced"},
    {0, "cubemap_irradiance"},
    {0, "cubemap_sh"},
    {0, "cubemap_sh_point"},
    {0, "cubemap_sh_occlusion"},
    {3, "local_reflection_mask"},
    {3, "local_reflection_filter"},
    {3, "local_reflection_gaussian_filter"},
    {3, "local_reflection_depth_filter"},
    {3, "local_reflection_specular"},
    {3, "local_reflection_specular_vec4"},
    {3, "local_reflection_jittered_copy"},
    {3, "local_reflection_debug"},
    {0, "debug_sh_volume_vtx"},
    {0, "debug_sh_volume_frag"},
    {0, "debug_sh_volume_hemi_light"},
    {3, "sh_volume_lighting"},
    {3, "sh_volume_cubemap_lighting"},
    {3, "sh_volume_clear_all_slices"},
    {3, "sh_volume_clear_single_slice"},
    {3, "sh_volume_point"},
    {3, "sh_volume_point_mrt"},
    {3, "sh_volume_rect_mrt"},
    {3, "sh_volume_copy_mrt"},
    {3, "sh_volume_copy_mrt_single_slice"},
    {3, "sh_volume_diff_update_mrt"},
    {3, "sh_volume_copy_cubemap_mrt"},
    {3, "sh_volume_cubemap_face_filter"},
    {2, "vdm"},
    {1, "cloud"},
    {1, "volume_mask_reducedepth"},
    {1, "volume_mask_layer"},
    {1, "volume_mask_raymarch"},
    {1, "volume_mask_drawtex"},
    {1, "volume_mask_debug"},
    {2, "sky_transmittance"},
    {2, "sky_irradiance"},
    {2, "sky_inscatter"},
    {2, "sky_delta_inscatter"},
    {2, "sky_copy_irradiance"},
    {2, "sky_copy_inscatter"},
    {2, "sky_bake_inscatter"},
    {2, "sky_bake_irradiance"},
    {2, "sky_bake_range_transmittance"},
    {2, "sky_postfx_sky"},
    {2, "sky_postfx_ground"},
    {1, "star_render"},
};

}  // namespace

ShaderHolder::ShaderHolder() : mArchiveOptions(true) {}

ShaderHolder::~ShaderHolder() {}

// NON_MATCHING: createInstance is generated by the macro below. Its inlined constructor is
// identical, but clang loads the three GOT entries (disposer vtable, class vtable and static
// disposer) in a different order.
SEAD_SINGLETON_DISPOSER_IMPL(ShaderHolder)

// NON_MATCHING: register allocation and instruction scheduling only. Every call and argument is
// emitted in the same order, the function has the same size as the original and it is only the
// choice of registers and the addressing of the shader archive name table that differ.
void ShaderHolder::initialize(sead::ArchiveRes* archive_res, sead::Heap* heap) {
    sead::ExpHeap* shader_heap =
        sead::ExpHeap::create(heap->getMaxAllocatableSize(8), "agl::detail::ShaderHolder", heap, 8,
                              sead::Heap::cHeapDirection_Forward, false);

    const u32 option = mArchiveOptions ^ 5;

    for (s32 i = 0; i < cNumShaderArchives; i++) {
        ResShaderArchive shader_archive;
        {
            sead::FormatFixedSafeString<1024> name("%s.%s", cShaderArchiveNames[i],
                                                   ResShaderArchiveData::getExtension());
            shader_archive = archive_res->getFile(name);
        }

        ResBinaryShaderArchive binary_archive;
        {
            sead::FormatFixedSafeString<1024> name("%s.%s", cShaderArchiveNames[i],
                                                   ResBinaryShaderArchiveData::getExtension());
            binary_archive = archive_res->getFile(name);
        }

        if (shader_archive.isValid() || binary_archive.isValid())
            mShaderProgramArchives[i].createWithOption(binary_archive, shader_archive, option,
                                                       shader_heap);
    }

    for (s32 i = 0; i < cNumShaderPrograms; i++) {
        const ShaderProgramInfo& info = cShaderProgramInfos[i];
        ShaderProgramArchive& shader_archive = mShaderProgramArchives[info.archiveIndex];

        if (!shader_archive.isValid()) {
            mShaderPrograms.pushBack(nullptr);
            continue;
        }

        ShaderProgram* program =
            shader_archive.getShaderProgram(shader_archive.searchShaderProgramIndex(info.name));
        mShaderPrograms.pushBack(program);

        switch (i) {
        case 0x0:
            program->createUniform(6, shader_heap);
            program->setUniformName(1, "cWorldViewMatrix[0]");
            program->setUniformName(0, "cWorldViewProjectionMatrix[0]");
            program->setUniformName(2, "cDiffuseColor0");
            program->setUniformName(3, "cDiffuseColor1");
            program->setUniformName(4, "cSpecularColor");
            program->setUniformName(5, "cViewLightDir");
            break;
        case 0x1:
            program->createUniform(5, shader_heap);
            program->setUniformName(0, "cNear");
            program->setUniformName(1, "cFar");
            program->setUniformName(2, "cDepth[0]");
            program->setUniformName(3, "cColor[0]");
            program->setUniformName(4, "cLineNum");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexDepth");
            break;
        case 0x2:
        case 0x3:
        case 0x4:
        case 0x5:
        case 0x6:
        case 0xa:
        case 0xb:
        case 0xc:
        case 0xd:
        case 0xe:
        case 0xf:
        case 0x10:
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x15:
        case 0x16:
        case 0x17:
        case 0x18:
        case 0x19:
        case 0x1a:
        case 0x1b:
        case 0x1c:
        case 0x1d:
        case 0x1e:
        case 0x1f:
        case 0x20:
        case 0x21:
        case 0x22:
        case 0x23:
        case 0x24:
        case 0x25:
        case 0x26:
        case 0x27:
        case 0x28:
        case 0x29:
        case 0x2a:
        case 0x2b:
        case 0x2c:
        case 0x2d:
        case 0x2e:
        case 0x2f:
        case 0x30:
        case 0x31:
        case 0x32:
        case 0x33:
        case 0x34:
        case 0x35:
        case 0x65:
            program->createAttribute(1, shader_heap);
            program->setAttributeName(0, "aPosition");
            program->createUniform(26, shader_heap);
            program->setUniformName(0, "uProjViewWorld[0]");
            program->setUniformName(1, "cTexSize");
            program->setUniformName(2, "uMipLevel");
            program->setUniformName(3, "uSlice");
            program->setUniformName(4, "uTexScale");
            program->setUniformName(5, "uTexRotate");
            program->setUniformName(6, "uTexTrans");
            program->setUniformName(7, "uMultiSampleNum");
            program->setUniformName(8, "uColor");
            program->setUniformName(9, "uColorMatrix[0]");
            program->setUniformName(10, "uTexFlipY");
            program->setUniformName(11, "uTexFetchAdjust");
            program->setUniformName(12, "cColorDriftR");
            program->setUniformName(13, "cColorDriftG");
            program->setUniformName(14, "cColorDriftB");
            program->setUniformName(15, "uColorT");
            program->setUniformName(16, "uColorB");
            program->setUniformName(17, "uCubeMapFace");
            program->setUniformName(18, "uBlurOffset");
            program->setUniformName(19, "uDepthNear");
            program->setUniformName(21, "uInvDepthRange");
            program->setUniformName(20, "uOneMinusNearDivFar");
            program->setUniformName(22, "cNV12DecodeParam");
            program->setUniformName(23, "uGamma");
            program->setUniformName(24, "uQuadTriangleZ");
            program->setUniformName(25, "uNormalizeValue");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "uTexture");
            program->setSamplerLocationName(1, "uTexture_1");
            break;
        case 0x7:
        case 0x8:
            program->createUniform(13, shader_heap);
            program->setUniformName(0, "c3DTexCoordOffset");
            program->setUniformName(1, "cHSBG");
            program->setUniformName(2, "cCurveA[0]");
            program->setUniformName(3, "cCurveB[0]");
            program->setUniformName(4, "cToyCam_Offset1");
            program->setUniformName(5, "cToyCam_Offset2");
            program->setUniformName(6, "cToyCam_Level1");
            program->setUniformName(7, "cToyCam_Level2");
            program->setUniformName(8, "cToyCam_Saturation1");
            program->setUniformName(9, "cToyCam_Saturation2");
            program->setUniformName(10, "cToyCam_Brightness");
            program->setUniformName(11, "cToyCam_Contrast");
            program->setUniformName(12, "cToyCam_MulColor");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cTexColor");
            program->setSamplerLocationName(1, "cTexCorrectionMap");
            break;
        case 0x9:
            program->createUniform(27, shader_heap);
            program->setUniformName(0, "uProjViewWorld[0]");
            program->setUniformName(1, "cTexSize");
            program->setUniformName(4, "uTexCoordScale");
            program->setUniformName(2, "uMipLevel");
            program->setUniformName(26, "uAlpha");
            program->createSamplerLocation(6, shader_heap);
            program->setSamplerLocationName(0, "uTexture");
            program->setSamplerLocationName(2, "uSnapColor");
            program->setSamplerLocationName(3, "uSnapDepth");
            program->setSamplerLocationName(5, "uTargetDepth");
            break;
        case 0x36:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cPositions[0]");
            program->setUniformName(1, "cClearColor");
            break;
        case 0x37:
            program->createUniform(5, shader_heap);
            program->setUniformName(0, "cWorld[0]");
            program->setUniformName(1, "cView[0]");
            program->setUniformName(2, "cProj[0]");
            program->setUniformName(3, "cColor");
            program->setUniformName(4, "cPosition[0]");
            break;
        case 0x38:
            program->createUniform(3, shader_heap);
            program->setUniformName(0, "cProjViewWorld[0]");
            program->setUniformName(1, "cArcInfo");
            program->setUniformName(2, "cColor");
            break;
        case 0x39:
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cPVW_Cylinder");
            program->setUniformName(1, "cPVW_Hemisphere");
            program->setUniformName(2, "cColor");
            program->setUniformName(3, "cHemisphereOffsetLocal");
            break;
        case 0x3a:
        case 0x3b:
            program->createAttribute(1, shader_heap);
            program->setAttributeName(0, "aPosition");
            program->createUniform(26, shader_heap);
            program->setUniformName(0, "uProjViewWorld[0]");
            program->setUniformName(2, "uMipLevel");
            program->createSamplerLocation(9, shader_heap);
            program->setSamplerLocationName(0, "uTextureColor_0");
            program->setSamplerLocationName(1, "uTextureColor_1");
            program->setSamplerLocationName(2, "uTextureColor_2");
            program->setSamplerLocationName(3, "uTextureColor_3");
            program->setSamplerLocationName(4, "uTextureColor_4");
            program->setSamplerLocationName(5, "uTextureColor_5");
            program->setSamplerLocationName(6, "uTextureColor_6");
            program->setSamplerLocationName(7, "uTextureColor_7");
            program->setSamplerLocationName(8, "uTextureDepth");
            break;
        case 0x3c:
        case 0x3d:
        case 0x3e:
        case 0x3f:
            program->createUniform(10, shader_heap);
            program->setUniformName(0, "cLuminanceWeight");
            program->setUniformName(1, "cThresholdParam");
            program->setUniformName(5, "cComposeColor");
            program->setUniformName(2, "cDepthParam0");
            program->setUniformName(3, "cDepthParam1");
            program->setUniformName(4, "cNearFarTexSize");
            program->setUniformName(6, "cGaussianParam");
            program->setUniformName(7, "cLuminanceParam");
            program->setUniformName(8, "cParam6");
            program->setUniformName(9, "cParam7");
            program->createSamplerLocation(3, shader_heap);
            program->setSamplerLocationName(0, "cTextureColor");
            program->setSamplerLocationName(1, "cTextureDepth");
            program->setSamplerLocationName(2, "cTextureLuminanceOffset");
            break;
        case 0x40:
            program->createUniform(5, shader_heap);
            program->setUniformName(1, "cParam");
            program->setUniformName(2, "cTexCoordCoeff0");
            program->setUniformName(3, "cTexCoordCoeff1");
            program->setUniformName(4, "cColorCorrectionCoeff");
            program->createSamplerLocation(5, shader_heap);
            program->setSamplerLocationName(0, "cExposureTexture");
            program->setSamplerLocationName(1, "cHDRImage");
            program->setSamplerLocationName(2, "cBloom");
            program->setSamplerLocationName(3, "cColorCorrectionTable");
            program->setSamplerLocationName(4, "cNormalizedLinearDepth");
            break;
        case 0x41:
        case 0x42:
        case 0x43:
        case 0x44:
        case 0x45:
        case 0x46:
        case 0x47:
            program->createUniform(13, shader_heap);
            program->setUniformName(0, "cParam0");
            program->setUniformName(1, "cIndirectTexParam");
            program->setUniformName(2, "cIndirectTexMtx0");
            program->setUniformName(3, "cIndirectTexMtx1");
            program->setUniformName(4, "cMulParam");
            program->setUniformName(5, "cAddParam");
            program->setUniformName(6, "cNearFarParam");
            program->setUniformName(7, "cTexParam");
            program->setUniformName(8, "cVignettingRadius");
            program->setUniformName(9, "cVignettingParam");
            program->setUniformName(10, "cVignettingTrans");
            program->setUniformName(11, "cVignettingColor");
            program->setUniformName(12, "cFarMulColor");
            program->createSamplerLocation(5, shader_heap);
            program->setSamplerLocationName(0, "cTexColor");
            program->setSamplerLocationName(1, "cTexDepth");
            program->setSamplerLocationName(2, "cTexMipMap");
            program->setSamplerLocationName(3, "cTexMipMapDepth");
            program->setSamplerLocationName(4, "cTexIndirect");
            break;
        case 0x48:
        case 0x49:
        case 0x4a:
        case 0x4b:
        case 0x4c:
            program->createUniform(12, shader_heap);
            program->setUniformName(0, "cFrameSize");
            program->setUniformName(1, "cFrameRCP1H");
            program->setUniformName(2, "cFrameRCPOffset");
            program->setUniformName(3, "cLumaCoeff");
            program->setUniformName(4, "cEdgeThreshold");
            program->setUniformName(5, "cQualityParam");
            program->setUniformName(6, "cAlphaOut");
            program->setUniformName(7, "cFinalPowerGL");
            program->setUniformName(8, "cPrevScreenCoordTrx[0]");
            program->setUniformName(9, "cNearFar");
            program->setUniformName(10, "cNearFarCache");
            program->setUniformName(11, "cDrawDepth");
            program->createSamplerLocation(5, shader_heap);
            program->setSamplerLocationName(0, "cTexBase");
            program->setSamplerLocationName(1, "cTexLuma");
            program->setSamplerLocationName(2, "cTexReduce");
            program->setSamplerLocationName(3, "cTexDepth");
            program->setSamplerLocationName(4, "cTexPrev");
            break;
        case 0x4d:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cFrameRCP");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cTexNormal");
            program->setSamplerLocationName(1, "cTexReduce");
            break;
        case 0x4e:
        case 0x4f:
        case 0x50:
        case 0x51:
        case 0x52:
        case 0x53:
        case 0x54:
            program->createImageLocation(3, shader_heap);
            program->setImageLocationName(0, "imOutputColor");
            program->setImageLocationName(1, "imEdgeCounter");
            program->setImageLocationName(2, "imEdgePosStorage");
            program->createShaderStorageBlock(1, shader_heap);
            program->setShaderStorageBlockName(0, "outputSSBO");
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->createUniform(6, shader_heap);
            program->setUniformName(0, "cScreenParam");
            program->setUniformName(1, "cSMAAEdgeParam");
            program->setUniformName(2, "cSMAAWeightCalcParam");
            program->setUniformName(3, "cSMAASubsampleIndices");
            program->setUniformName(4, "cVelocityMapParam");
            program->setUniformName(5, "cSMAAComposeParam");
            program->createSamplerLocation(8, shader_heap);
            program->setSamplerLocationName(0, "cTextureCurColor");
            program->setSamplerLocationName(1, "cTexturePrevColor");
            program->setSamplerLocationName(2, "cTextureVelocityMap");
            program->setSamplerLocationName(3, "cTextureLuminanceMap");
            program->setSamplerLocationName(3, "cTextureLuminanceMap");
            program->setSamplerLocationName(4, "cTextureEdgeMap");
            program->setSamplerLocationName(5, "cTextureBlendWeightMap");
            program->setSamplerLocationName(6, "cTextureSMAAArea");
            program->setSamplerLocationName(7, "cTextureSMAASearch");
            break;
        case 0x55:
        case 0x56:
            program->createUniformBlock(3, shader_heap);
            program->setUniformBlockName(0, "Light");
            program->setUniformBlockName(1, "LightView");
            program->setUniformBlockName(2, "LightMip");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cLUT");
            program->setSamplerLocationName(1, "cNormal");
            break;
        case 0x57:
            program->createUniformBlock(2, shader_heap);
            program->setUniformBlockName(0, "BlendInfo");
            program->setUniformBlockName(1, "ProbeSH");
            program->createSamplerLocation(3, shader_heap);
            program->setSamplerLocationName(0, "cNormal");
            program->setSamplerLocationName(1, "cLightMap0");
            program->setSamplerLocationName(2, "cLightMap1");
            break;
        case 0x58:
        case 0x59:
        case 0x5a:
            program->createUniformBlock(4, shader_heap);
            program->setUniformBlockName(0, "Context");
            program->setUniformBlockName(1, "PointLightView");
            program->setUniformBlockName(2, "SpotLightView");
            program->setUniformBlockName(3, "ProjLightView");
            program->createSamplerLocation(6, shader_heap);
            program->setSamplerLocationName(0, "cDepth");
            program->setSamplerLocationName(1, "cNormal");
            program->setSamplerLocationName(2, "cSpecPowTable");
            program->setSamplerLocationName(3, "cProjTex");
            program->setSamplerLocationName(4, "cDepthShadow");
            program->setSamplerLocationName(5, "cAlbedo");
            break;
        case 0x5b:
            program->createUniform(3, shader_heap);
            program->setUniformName(0, "cWVP[0]");
            program->setUniformName(1, "cColor");
            program->setUniformName(2, "cSpotCone_CenterScale");
            break;
        case 0x5c:
        case 0x5d:
            program->createAttribute(1, shader_heap);
            program->setAttributeName(0, "aPosition");
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cTexOffsetScale");
            program->setUniformName(1, "cTexWidthInv");
            program->setUniformName(2, "cTexOffsetAdjust");
            program->setUniformName(3, "c3DTexCoordOffset");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            break;
        case 0x5e:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "uParam0");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "uTexture");
            break;
        case 0x5f:
            program->createUniform(7, shader_heap);
            program->setUniformName(0, "cTexFlipY");
            program->setUniformName(1, "cCubeMapFace");
            program->setUniformName(2, "cCubeMapArrayIndex");
            program->setUniformName(3, "cMipLevel");
            program->setUniformName(4, "cTextureWidth");
            program->setUniformName(5, "cAngleScale");
            program->setUniformName(6, "cOffsetScale");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "sTexCube");
            break;
        case 0x60:
            program->createUniform(5, shader_heap);
            program->setUniformName(0, "cTexFlipY");
            program->setUniformName(2, "cCubeMapFace");
            program->setUniformName(3, "cCubeMapArrayIndex");
            program->setUniformName(1, "cMipLevel");
            program->setUniformName(4, "cTextureWidth");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "sTexCube");
            program->setSamplerLocationName(1, "sTexCorrectValue");
            break;
        case 0x61:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cTexFlipY");
            program->setUniformName(1, "cTextureWidth");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "sTexHeadArray");
            break;
        case 0x62:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cTexFlipY");
            program->setUniformName(1, "cTextureWidth");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "sTexHead");
            break;
        case 0x63:
            program->createUniform(7, shader_heap);
            program->setUniformName(0, "cTexFlipY");
            program->setUniformName(1, "cMipLevel");
            program->setUniformName(2, "cCubeMapFace");
            program->setUniformName(3, "cCubeMapArrayIndex");
            program->setUniformName(4, "cTextureWidth");
            program->setUniformName(5, "cDynamicRange");
            program->setUniformName(6, "cHDRDecodePower");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "sTexCube");
            program->setSamplerLocationName(1, "sTexCorrectValue");
            break;
        case 0x64:
            program->createUniform(8, shader_heap);
            program->setUniformName(0, "cProjMtx[0]");
            program->setUniformName(1, "cViewMtx[0]");
            program->setUniformName(2, "cCenterPos");
            program->setUniformName(3, "cAspect");
            program->setUniformName(4, "cScale");
            program->setUniformName(5, "cColor");
            program->setUniformName(6, "cIntensity");
            program->setUniformName(7, "cTexFlipY");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "sTexture");
            break;
        case 0x66:
            program->createAttribute(4, shader_heap);
            program->setAttributeName(0, "aPosition");
            program->setAttributeName(1, "aBlendWeight");
            program->setAttributeName(2, "aBlendIndex");
            program->setAttributeName(3, "aTexCoord0");
            program->createUniformBlock(4, shader_heap);
            program->setUniformBlockName(0, "View");
            program->setUniformBlockName(1, "Skeleton");
            program->setUniformBlockName(2, "Material");
            program->setUniformBlockName(3, "Shape");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cAlbedo");
            break;
        case 0x67:
            program->createUniform(10, shader_heap);
            program->setUniformName(0, "cProjViewMtx[0]");
            program->setUniformName(1, "cWorldMtx[0]");
            program->setUniformName(2, "cCamWorld");
            program->setUniformName(3, "cUseReflection");
            program->setUniformName(4, "cUseMipLevel");
            program->setUniformName(5, "cDynamicRange");
            program->setUniformName(6, "cHDRDecodePower");
            program->setUniformName(7, "cAlphaAdd");
            program->setUniformName(8, "cMipLevel");
            program->setUniformName(9, "cCubeMapArrayIndex");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "sTexCube");
            program->setSamplerLocationName(1, "sTexCorrectValue");
            break;
        case 0x68:
            program->createUniform(5, shader_heap);
            program->setUniformName(0, "cPVW[0]");
            program->setUniformName(1, "cNearFarParam");
            program->setUniformName(2, "cInvTextureSize");
            program->setUniformName(3, "cTextureIndex");
            program->setUniformName(4, "cTextureIndexY");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            break;
        case 0x69:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cInvTexSize");
            program->setUniformName(1, "cSlice");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            break;
        case 0x6a:
            program->createUniformBlock(2, shader_heap);
            program->setUniformBlockName(0, "RaymarchContext");
            program->setUniformBlockName(1, "ShadowContext");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSamplerLinearDepth");
            program->setSamplerLocationName(1, "cSamplerDepthShadow");
            break;
        case 0x6b:
        case 0x6c:
        case 0x6d:
        case 0x6e:
            program->createUniform(7, shader_heap);
            program->setUniformName(0, "cAOParam0");
            program->setUniformName(1, "cAOParam1");
            program->setUniformName(2, "cAOParam2");
            program->setUniformName(3, "cNearFar");
            program->setUniformName(4, "cInvTexSize");
            program->setUniformName(5, "cSamplePoint[0]");
            program->setUniformName(6, "cRotate[0]");
            program->createSamplerLocation(4, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            program->setSamplerLocationName(1, "cTextureRotate");
            program->setSamplerLocationName(2, "cTextureDepth");
            program->setSamplerLocationName(3, "cTextureMask");
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "cAO_UB");
            break;
        case 0x6f:
            program->createUniform(6, shader_heap);
            program->setUniformName(0, "cCameraParam");
            program->setUniformName(1, "cFrustumCorner");
            program->setUniformName(2, "cFrustumCorner2");
            program->setUniformName(3, "cTextureSize");
            program->setUniformName(4, "cParam0");
            program->setUniformName(5, "cParam1");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSamplerLinearDepth");
            program->setSamplerLocationName(1, "cSamplerNormal");
            break;
        case 0x70:
            program->createUniformBlock(4, shader_heap);
            program->setUniformBlockName(0, "View");
            program->setUniformBlockName(1, "AABB");
            program->setUniformBlockName(2, "Sphere");
            program->setUniformBlockName(3, "Cylinder");
            break;
        case 0x72:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Context");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cDepth");
            break;
        case 0x73:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Element");
            program->createSamplerLocation(3, shader_heap);
            program->setSamplerLocationName(0, "cOcclusion");
            program->setSamplerLocationName(1, "cTexture");
            program->setSamplerLocationName(2, "cTexture2");
            break;
        case 0x74:
        case 0x75:
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cTexSizeRCP");
            program->setUniformName(1, "cReferLevel");
            program->setUniformName(2, "cReferSlice");
            program->setUniformName(3, "cReferFace");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            break;
        case 0x76:
            program->createUniformBlock(3, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->setUniformBlockName(1, "SphereBlock");
            program->setUniformBlockName(2, "CylinderBlock");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cLinearDepth");
            program->setSamplerLocationName(1, "cTexColor");
            break;
        case 0x77:
        case 0x78:
            program->createUniform(3, shader_heap);
            program->setUniformName(0, "cRadius");
            program->setUniformName(1, "cBlurPosition");
            program->setUniformName(2, "cVtxColor[0]");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            break;
        case 0x79:
            program->createUniform(8, shader_heap);
            program->setUniformName(0, "cTanFovyHalf");
            program->setUniformName(1, "cProjOffset");
            program->setUniformName(2, "cSrcStep");
            program->setUniformName(3, "cDstStep");
            program->setUniformName(4, "cIntensity");
            program->setUniformName(5, "cRange");
            program->setUniformName(7, "cSteep");
            program->setUniformName(6, "cNear");
            program->createSamplerLocation(8, shader_heap);
            program->setSamplerLocationName(0, "cSrcLight");
            program->setSamplerLocationName(1, "cSrcAlbedo");
            program->setSamplerLocationName(2, "cSrcDepth");
            program->setSamplerLocationName(3, "cSrcNormal");
            program->setSamplerLocationName(4, "cSrcPos");
            program->setSamplerLocationName(5, "cDstAlbedo");
            program->setSamplerLocationName(6, "cDstDepth");
            program->setSamplerLocationName(7, "cDstNormal");
            break;
        case 0x7a:
            program->createUniform(10, shader_heap);
            program->setUniformName(0, "cTanFovyHalf");
            program->setUniformName(1, "cProjOffset");
            program->setUniformName(2, "cSrcStep");
            program->setUniformName(3, "cDstStep");
            program->setUniformName(4, "cIntensity");
            program->setUniformName(5, "cRange");
            program->setUniformName(7, "cSteep");
            program->setUniformName(6, "cNear");
            program->setUniformName(8, "cPow");
            program->setUniformName(9, "cInflate");
            program->createSamplerLocation(8, shader_heap);
            program->setSamplerLocationName(0, "cSrcLight");
            program->setSamplerLocationName(1, "cSrcAlbedo");
            program->setSamplerLocationName(2, "cSrcDepth");
            program->setSamplerLocationName(3, "cSrcNormal");
            program->setSamplerLocationName(4, "cSrcPos");
            program->setSamplerLocationName(5, "cDstAlbedo");
            program->setSamplerLocationName(6, "cDstDepth");
            program->setSamplerLocationName(7, "cDstNormal");
            break;
        case 0x7b:
        case 0x7c:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cStep");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            break;
        case 0x7d:
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cTanFovyHalf");
            program->setUniformName(1, "cProjOffset");
            program->setUniformName(2, "cRange");
            program->setUniformName(3, "cNear");
            program->createSamplerLocation(3, shader_heap);
            program->setSamplerLocationName(0, "cLight");
            program->setSamplerLocationName(1, "cAlbedo");
            program->setSamplerLocationName(2, "cDepth");
            break;
        case 0x7e:
            program->createUniform(6, shader_heap);
            program->setUniformName(0, "cTanFovyHalf");
            program->setUniformName(1, "cProjOffset");
            program->setUniformName(2, "cSrcStep");
            program->setUniformName(3, "cDstStep");
            program->setUniformName(4, "cRange");
            program->setUniformName(5, "cNear");
            program->createSamplerLocation(7, shader_heap);
            program->setSamplerLocationName(0, "cSrcLight0");
            program->setSamplerLocationName(1, "cSrcLight1");
            program->setSamplerLocationName(2, "cSrcNormal");
            program->setSamplerLocationName(3, "cSrcDepth");
            program->setSamplerLocationName(4, "cDstAlbedo");
            program->setSamplerLocationName(5, "cDstNormal");
            program->setSamplerLocationName(6, "cDstDepth");
            break;
        case 0x7f:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cThreshold");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSrc0");
            program->setSamplerLocationName(1, "cSrc1");
            break;
        case 0x80:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cParam0");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cHeightTexture");
            break;
        case 0x81:
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cParam0");
            program->setUniformName(1, "cParam1");
            program->setUniformName(2, "cParam2");
            program->setUniformName(3, "cParam3");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            program->setSamplerLocationName(1, "cPrevTexture");
            break;
        case 0x82:
            program->createUniform(6, shader_heap);
            program->setUniformName(0, "cTanFovyHalf");
            program->setUniformName(1, "cProjOffset");
            program->setUniformName(2, "cBias");
            program->setUniformName(3, "cStep");
            program->setUniformName(4, "cDepthCorrection");
            program->setUniformName(5, "cAlpha");
            program->createSamplerLocation(3, shader_heap);
            program->setSamplerLocationName(0, "cSrcLight");
            program->setSamplerLocationName(1, "cSrcDepth");
            program->setSamplerLocationName(2, "cBiasTex");
            break;
        case 0x83:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cWeight");
            program->setUniformName(1, "cAlpha");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            break;
        case 0x84:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cSrcStep");
            program->setUniformName(1, "cAlpha");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSrc0");
            program->setSamplerLocationName(1, "cSrc1");
            break;
        case 0x85:
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cBaseDepth");
            program->setUniformName(1, "cNear");
            program->setUniformName(2, "cRange");
            program->setUniformName(3, "cOneMinusNearDivFar");
            program->createSamplerLocation(6, shader_heap);
            program->setSamplerLocationName(0, "cSss0");
            program->setSamplerLocationName(1, "cSss1");
            program->setSamplerLocationName(2, "cSss2");
            program->setSamplerLocationName(3, "cNoSss");
            program->setSamplerLocationName(4, "cDepth");
            program->setSamplerLocationName(5, "cTrans");
            break;
        case 0x86:
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            program->setSamplerLocationName(1, "cWeight");
            break;
        case 0x87:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Seed");
            break;
        case 0x88:
            program->createUniform(3, shader_heap);
            program->setUniformName(0, "cSrcStep");
            program->setUniformName(1, "cAlpha");
            program->setUniformName(2, "cColor");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            break;
        case 0x89:
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            break;
        case 0x8a:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cColor");
            break;
        case 0x8b:
            program->createUniform(6, shader_heap);
            program->setUniformName(0, "cGhostDispersal");
            program->setUniformName(1, "cGhostColor[0]");
            program->setUniformName(2, "cHaloWidth");
            program->setUniformName(3, "cHaloColor");
            program->setUniformName(4, "cChromaDistortion");
            program->setUniformName(5, "cColor");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            break;
        case 0x8c:
            program->createUniform(4, shader_heap);
            program->setUniformName(0, "cSrcStep");
            program->setUniformName(1, "cAlpha");
            program->setUniformName(2, "cThreshold");
            program->setUniformName(3, "cColor");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSrc");
            break;
        case 0x8d:
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cColor");
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cParam0");
            break;
        case 0x8e:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->createSamplerLocation(6, shader_heap);
            program->setSamplerLocationName(0, "cLinearDepth");
            program->setSamplerLocationName(1, "cAoBuffer");
            program->setSamplerLocationName(2, "texDynamicShadowCascade");
            program->setSamplerLocationName(3, "texDynamicShadow");
            program->setSamplerLocationName(4, "texStaticDepthShadow");
            program->setSamplerLocationName(5, "texModifyOffset");
            break;
        case 0x8f:
        case 0x90:
            program->createUniform(7, shader_heap);
            program->setUniformName(0, "cW[0]");
            program->setUniformName(1, "cBP[0]");
            program->setUniformName(2, "cRayArray[0]");
            program->setUniformName(3, "cRayParamS");
            program->setUniformName(4, "cRayParamF");
            program->setUniformName(5, "cParamCamera");
            program->setUniformName(6, "cFrustumCorner");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSamplerDepth");
            program->setSamplerLocationName(1, "cSamplerMask");
            break;
        case 0x91:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cDepthTexture");
            program->setSamplerLocationName(1, "cTexture");
            break;
        case 0x92:
            program->createUniformBlock(3, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->setUniformBlockName(1, "Trail");
            program->setUniformBlockName(2, "Counter");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cDepthTexture");
            program->setSamplerLocationName(1, "cTexture");
            break;
        case 0x93:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            break;
        case 0x94:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "Common");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cTexture");
            program->setSamplerLocationName(1, "cLinearDepthTexture");
            break;
        case 0x95:
            program->createUniform(3, shader_heap);
            program->setUniformName(0, "cPVW[0]");
            program->setUniformName(1, "cWorld[0]");
            program->setUniformName(2, "cColor");
            break;
        case 0x96:
            program->createUniformBlock(5, shader_heap);
            program->setUniformBlockName(0, "View");
            program->setUniformBlockName(1, "ShapeMask");
            program->setUniformBlockName(2, "ShapeInfo");
            break;
        case 0x97:
        case 0x98:
        case 0x99:
            program->createUniformBlock(5, shader_heap);
            program->setUniformBlockName(0, "View");
            program->setUniformBlockName(3, "PointMask");
            program->setUniformBlockName(4, "PointInfo");
            break;
        case 0x9a:
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "sTexCube");
            program->createUniform(6, shader_heap);
            program->setUniformName(0, "cTexFlipY");
            program->setUniformName(1, "cCubeMapFace");
            program->setUniformName(2, "cCubeMapArrayIndex");
            program->setUniformName(3, "cAngleParam");
            program->setUniformName(4, "cMipLevel");
            break;
        case 0x9b:
        case 0x9c:
        case 0x9d:
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cColorCube");
            program->setSamplerLocationName(1, "cLinearDepthCube");
            program->createUniform(7, shader_heap);
            program->setUniformName(0, "cAngleParam");
            program->setUniformName(1, "cMipLevel");
            program->setUniformName(2, "cCalcSHParam");
            program->setUniformName(3, "cDistanceParam");
            program->setUniformName(4, "cPointSampleWorldNormal");
            program->setUniformName(5, "cNearFarParam");
            program->setUniformName(6, "cOcclusionParam");
            break;
        case 0x9e:
            program->createUniformBlock(3, shader_heap);
            program->setUniformBlockName(0, "ViewContext");
            program->setUniformBlockName(2, "FilterContext");
            program->setUniformBlockName(1, "ReflectionContext");
            program->createSamplerLocation(9, shader_heap);
            program->setSamplerLocationName(0, "cViewNormalTexture");
            program->setSamplerLocationName(1, "cLinearDepthTexture");
            program->setSamplerLocationName(2, "cRoughnessTexture");
            break;
        case 0x9f:
        case 0xa0:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "FilterContext");
            program->createSamplerLocation(9, shader_heap);
            program->setSamplerLocationName(0, "cViewNormalTexture");
            program->setSamplerLocationName(1, "cLinearDepthTexture");
            program->setSamplerLocationName(5, "cFilterInputTexture");
            break;
        case 0xa1:
            program->createUniformBlock(2, shader_heap);
            program->setUniformBlockName(0, "ViewContext");
            program->setUniformBlockName(1, "FilterContext");
            program->createSamplerLocation(9, shader_heap);
            program->setSamplerLocationName(0, "cViewNormalTexture");
            program->setSamplerLocationName(1, "cLinearDepthTexture");
            program->setSamplerLocationName(5, "cFilterInputTexture");
            break;
        case 0xa2:
        case 0xa3:
        case 0xa5:
            program->createUniformBlock(3, shader_heap);
            program->setUniformBlockName(0, "ViewContext");
            program->setUniformBlockName(1, "ReflectionContext");
            program->setUniformBlockName(2, "FilterContext");
            program->createSamplerLocation(9, shader_heap);
            program->setSamplerLocationName(0, "cViewNormalTexture");
            program->setSamplerLocationName(1, "cLinearDepthTexture");
            program->setSamplerLocationName(3, "cColorTexture");
            program->setSamplerLocationName(4, "cReflectionCacheTexture");
            program->setSamplerLocationName(6, "cJitteredTexture");
            program->setSamplerLocationName(2, "cRoughnessTexture");
            program->setSamplerLocationName(7, "cReflectionHistoryTexture");
            break;
        case 0xa4:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "FilterContext");
            program->createSamplerLocation(9, shader_heap);
            program->setSamplerLocationName(5, "cFilterInputTexture");
            break;
        case 0xa6:
        case 0xa7:
        case 0xa8:
            program->createUniformBlock(1, shader_heap);
            program->setUniformBlockName(0, "DebugContext");
            program->createSamplerLocation(4, shader_heap);
            program->setSamplerLocationName(0, "cLightTexture0");
            program->setSamplerLocationName(1, "cLightTexture1");
            program->setSamplerLocationName(2, "cLightTexture2");
            program->setSamplerLocationName(3, "cLightTexture3");
            break;
        case 0xa9:
        case 0xaa:
            program->createUniformBlock(2, shader_heap);
            program->setUniformBlockName(0, "VoxelContext");
            program->setUniformBlockName(1, "ProbeContext");
            program->createSamplerLocation(7, shader_heap);
            program->setSamplerLocationName(0, "cViewNormalTexture");
            program->setSamplerLocationName(1, "cLinearDepthTexture");
            program->setSamplerLocationName(2, "cLightTexture0");
            program->setSamplerLocationName(3, "cLightTexture1");
            program->setSamplerLocationName(4, "cLightTexture2");
            program->setSamplerLocationName(5, "cLightTexture3");
            program->setSamplerLocationName(6, "cNormalCubeMapTexture");
            break;
        case 0xab:
        case 0xac:
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSHTexture");
            break;
        case 0xad:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cPointInfoArray");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSHTexture");
            break;
        case 0xae:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cSHParam3");
            program->setUniformName(1, "cPointInfoArray");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cSHTexture");
            break;
        case 0xaf:
            program->createUniform(3, shader_heap);
            program->setUniformName(0, "cSrcSHParam3");
            program->setUniformName(1, "cSliceParam");
            program->setUniformName(2, "cRectInfoArray");
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cSHTexture");
            program->setSamplerLocationName(1, "cLightTexture3");
            break;
        case 0xb0:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cCopyRectInfoArray");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture3d_0");
            break;
        case 0xb1:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cCopyRectInfoArray");
            program->setUniformName(1, "cCopyParam");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cTexture3d_0");
            break;
        case 0xb2:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cCopyRectInfoArray");
            program->setUniformName(1, "cUpdateParam");
            program->createSamplerLocation(4, shader_heap);
            program->setSamplerLocationName(0, "cLightTexture0");
            program->setSamplerLocationName(1, "cLightTexture1");
            program->setSamplerLocationName(2, "cLightTexture2");
            program->setSamplerLocationName(3, "cLightTexture3");
            break;
        case 0xb3:
            program->createSamplerLocation(2, shader_heap);
            program->setSamplerLocationName(0, "cNormal");
            program->setSamplerLocationName(1, "cSrcSamplerCube");
            break;
        case 0xb4:
            program->createUniform(1, shader_heap);
            program->setUniformName(0, "cNearFarParam");
            program->createSamplerLocation(1, shader_heap);
            program->setSamplerLocationName(0, "cNonLinearDepthTexture");
            break;
        case 0xb5:
            program->createUniform(2, shader_heap);
            program->setUniformName(0, "cInvTexSize");
            program->setUniformName(1, "cVarianceMax");
            program->createSamplerLocation(3, shader_heap);
            program->setSamplerLocationName(0, "cTextureColor");
            program->setSamplerLocationName(1, "cTextureDepth");
            program->setSamplerLocationName(2, "cTextureLinearDepth");
            break;
        case 0xb6:
            program->createUniformBlock(2, shader_heap);
            program->setUniformBlockName(0, "View");
            program->setUniformBlockName(1, "Common");
            program->createSamplerLocation(5, shader_heap);
            program->setSamplerLocationName(0, "cBaseTexture");
            program->setSamplerLocationName(1, "cNoiseTexture");
            program->setSamplerLocationName(2, "cBaseTexture_Blend");
            program->setSamplerLocationName(3, "cNoiseTexture_Blend");
            program->setSamplerLocationName(4, "cScatterTexture");
            break;
        case 0xb7:
        case 0xb8:
        case 0xb9:
        case 0xba:
        case 0xbb:
            program->createUniform(12, shader_heap);
            program->setUniformName(0, "cArrayIndex");
            program->setUniformName(9, "cSizeRCP");
            program->setUniformName(1, "cViewInvMtx[0]");
            program->setUniformName(2, "cLayerTrans");
            program->setUniformName(3, "cLayerRenderInfo");
            program->setUniformName(4, "cLayerNum");
            program->setUniformName(5, "cHeightAttenuation");
            program->setUniformName(6, "cDepthShadowProj[0]");
            program->setUniformName(7, "cDepthShadowLength[0]");
            program->setUniformName(8, "cDepthShadowAmplifier");
            program->setUniformName(10, "cViewProjMtx[0]");
            program->setUniformName(11, "cColor");
            program->createSamplerLocation(4, shader_heap);
            program->setSamplerLocationName(0, "cDepthTex");
            program->setSamplerLocationName(1, "cDepthShadowTex");
            program->setSamplerLocationName(2, "cMaskTex");
            program->setSamplerLocationName(3, "cVolumeTex");
            break;
        }
    }

    if (mShaderProgramArchives[2].isValid())
        pfx::Sky::setUpShader(&mShaderProgramArchives[2], shader_heap);
    if (mShaderProgramArchives[1].isValid())
        eft::Star::setUpShader(&mShaderProgramArchives[1], shader_heap);
    if (mShaderProgramArchives[0].isValid())
        mShaderProgramArchives[0].setUp();
    if (mShaderProgramArchives[1].isValid())
        mShaderProgramArchives[1].setUp();
    if (mShaderProgramArchives[2].isValid())
        mShaderProgramArchives[2].setUp();
    if (mShaderProgramArchives[3].isValid())
        mShaderProgramArchives[3].setUp();
    if (mShaderProgramArchives[4].isValid())
        mShaderProgramArchives[4].setUp();
    if (mShaderProgramArchives[5].isValid())
        mShaderProgramArchives[5].setUp();

    shader_heap->destroy();
}

}  // namespace agl::detail
