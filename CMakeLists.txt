project(agl CXX ASM)

add_library(agl OBJECT
  include/common/aglDisplayList.h
  include/common/aglDrawContext.h
  include/common/aglGPUCommon.hpp
  include/common/aglGPUMemAddr.h
  include/common/aglGPUMemBlock.h
  include/common/aglInitArg.h
  include/common/aglInitialize.h
  include/common/aglRenderBuffer.h
  include/common/aglRenderTarget.h
  include/common/aglResBinaryShaderArchive.h
  include/common/aglResBinaryShaderProgram.h
  include/common/aglResCommon.h
  include/common/aglResShaderArchive.h
  include/common/aglResShaderBinary.h
  include/common/aglResShaderMacro.h
  include/common/aglResShaderProgram.h
  include/common/aglResShaderSource.h
  include/common/aglResShaderSymbol.h
  include/common/aglResShaderVariation.h
  include/common/aglShader.h
  include/common/aglShaderCompileInfo.h
  include/common/aglShaderEnum.h
  include/common/aglShaderLocation.h
  include/common/aglShaderProgram.h
  include/common/aglShaderProgramArchive.h
  include/common/aglTextureData.h
  include/common/aglTextureDataSerializer.h
  include/common/aglTextureEnum.h
  include/common/aglTextureFormatInfo.h
  include/common/aglVertexBuffer.h
  include/detail/aglDynamicUniformBlock.h
  include/detail/aglFileIOMgr.h
  include/detail/aglGPUMemBlockMgr.h
  include/detail/aglMemoryPoolHeap.h
  include/detail/aglPrivateResource.h
  include/detail/aglRootNode.h
  include/detail/aglShaderHolder.h
  include/detail/aglSurface.h
  include/detail/aglTextureDataUtil.h
  include/driver/aglGraphicsDriverMgr.h
  include/driver/aglNVNMgr.h
  include/driver/aglNVNimage.h
  include/driver/aglNVNsampler.h
  include/driver/aglNVNtexture.h
  include/environment/aglEnvObj.h
  include/environment/aglEnvObjBuffer.h
  include/environment/aglEnvObjMgr.h
  include/environment/aglEnvObjSet.h
  include/environment/aglEnvObjSetMgr.h
  include/environment/aglFog.h
  include/environment/aglLight.h
  include/environment/aglProjector.h
  include/effect/aglFxOfxLensFlare.h
  include/g3d/aglNW4FToNN.h
  include/g3d/aglVertexFormatInfo.h
  include/lght/aglLocalReflection.h
  include/postfx/aglBloom.h
  include/postfx/aglDepthOfField.h
  include/postfx/aglFlareFilter.h
  include/postfx/aglGlareFilter.h
  include/shader_text/aglShaderTextClause.h
  include/shader_text/aglShaderTextDefineLinker.h
  include/shader_text/aglShaderTextExpressionEvaluator.h
  include/shader_text/aglShaderTextLexer.h
  include/shader_text/aglShaderTextPreprocessor.h
  include/shader_text/aglShaderTextSyntaxTree.h
  include/utility/aglAtomicPtrArray.h
  include/utility/aglDebugTextureDrawer.h
  include/utility/aglDevTools.h
  include/utility/aglDynamicTextureAllocator.h
  include/utility/aglINamedObjIndexCallback.h
  include/utility/aglParameter.h
  include/utility/aglParameterCurve.hpp
  include/utility/aglParameterIO.h
  include/utility/aglParameterList.h
  include/utility/aglParameterObj.h
  include/utility/aglParameterStringMgr.h
  include/utility/aglPrimitiveShape.h
  include/utility/aglPrimitiveTexture.h
  include/utility/aglPrimitiveVertex.h
  include/utility/aglResParameter.h
  include/utility/aglScreenShotMgr.h
  include/utility/aglTextureDataEx.h
  include/utility/aglTextureMemoryAllocator.h
  include/utility/aglVertexAttributeHolder.h
  src/common/aglGPUMemBlock.cpp
  src/common/aglInitialize.cpp
  src/common/aglShaderLocation.cpp
  src/common/aglVertexBuffer.cpp
  src/detail/aglFileIOMgr.cpp
  src/detail/aglGPUMemBlockMgr.cpp
  src/detail/aglTextureDataUtil.cpp
  src/driver/aglGraphicsDriverMgr.cpp
  src/driver/aglNVNMgr.cpp
  src/environment/aglEnvObj.cpp
  src/environment/aglEnvObjSetMgr.cpp
  src/g3d/aglVertexFormatInfo.cpp
  src/utility/aglAtomicPtrArray.cpp
  src/utility/aglParameter.cpp
  src/utility/aglParameterIO.cpp
  src/utility/aglParameterList.cpp
  src/utility/aglParameterObj.cpp
  src/utility/aglParameterStringMgr.cpp
  src/utility/aglPrimitiveVertex.cpp
  src/utility/aglResParameter.cpp
  src/utility/aglScreenShotMgr.cpp
  src/utility/aglTextureDataEx.cpp
  src/utility/aglVertexAttributeHolder.cpp
  src/utility/common/aglResCommon.cpp
  src/utility/common/aglResShaderArchive.cpp
  src/lght/aglLocalReflection.cpp
  src/postfx/aglFlareFilter.cpp
  src/postfx/aglGlareFilter.cpp
  src/effect/aglFxOfxLensFlare.cpp
)

target_compile_options(agl PRIVATE -fno-exceptions)
target_compile_options(agl PRIVATE -fno-strict-aliasing)
target_compile_options(agl PRIVATE -Wno-invalid-offsetof)
target_include_directories(agl PUBLIC include/)
target_include_directories(agl PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_include_directories(agl PRIVATE ${CMAKE_SOURCE_DIR}/lib/gsys/include)

if(NOT TARGET sead)
  add_subdirectory(../sead)
endif()
target_link_libraries(agl PUBLIC sead)
