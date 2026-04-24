if(ANDROID)
  add_library(CortexKernelAILiteRT SHARED LiteRTConnector.cpp)
  set_target_properties(CortexKernelAILiteRT PROPERTIES OUTPUT_NAME
                                                       CortexKernelAILiteRT)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelAILiteRT SHARED LiteRTConnector.cpp)
else()
  add_library(CortexKernelAILiteRT STATIC LiteRTConnector.cpp)
endif()

set_target_properties(
  CortexKernelAILiteRT
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(CortexKernelAILiteRT PROPERTIES GLUECODIUM_KOTLIN_PACKAGE
                                                       "com.cortexswarm")
  target_link_options(CortexKernelAILiteRT PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()

gluecodium_generate(CortexKernelAILiteRT GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  CortexKernelAILiteRT PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../../idl/connectors/ai/litert/LiteRT.lime")

target_link_libraries(CortexKernelAILiteRT PRIVATE CortexKernelCore)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    CortexKernelAILiteRT COMMON_FRAMEWORK CortexKernelCore FRAMEWORKS
    CortexKernelCore)
endif()

target_compile_options(
  CortexKernelAILiteRT
  PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
