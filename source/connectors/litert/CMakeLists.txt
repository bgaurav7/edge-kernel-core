if(ANDROID)
  add_library(CortexKernelConnectorsLiteRT SHARED LiteRTConnector.cpp)
  set_target_properties(CortexKernelConnectorsLiteRT
                        PROPERTIES OUTPUT_NAME CortexKernelConnectorsLiteRT)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelConnectorsLiteRT SHARED LiteRTConnector.cpp)
else()
  add_library(CortexKernelConnectorsLiteRT STATIC LiteRTConnector.cpp)
endif()

set_target_properties(
  CortexKernelConnectorsLiteRT
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(CortexKernelConnectorsLiteRT
                        PROPERTIES GLUECODIUM_KOTLIN_PACKAGE "com.cortexswarm")
  target_link_options(CortexKernelConnectorsLiteRT PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()

gluecodium_generate(CortexKernelConnectorsLiteRT GENERATORS
                    ${_gluecodium_generators} MAIN_ONLY)

gluecodium_target_lime_sources(
  CortexKernelConnectorsLiteRT PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/connectors/litert/LiteRT.lime")

target_link_libraries(CortexKernelConnectorsLiteRT PRIVATE CortexKernel)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    CortexKernelConnectorsLiteRT COMMON_FRAMEWORK CortexKernel FRAMEWORKS
    CortexKernel)
endif()

target_compile_options(
  CortexKernelConnectorsLiteRT
  PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
