if(ANDROID)
  add_library(CortexKernelAiLiteRt SHARED LiteRtChatCompletion.cpp)
  set_target_properties(CortexKernelAiLiteRt PROPERTIES OUTPUT_NAME
                                                        CortexKernelAiLiteRt)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelAiLiteRt SHARED LiteRtChatCompletion.cpp)
else()
  add_library(CortexKernelAiLiteRt STATIC LiteRtChatCompletion.cpp)
endif()

set_target_properties(
  CortexKernelAiLiteRt
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(CortexKernelAiLiteRt
                        PROPERTIES GLUECODIUM_KOTLIN_PACKAGE "com.cortexswarm")
  target_link_options(CortexKernelAiLiteRt PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()

gluecodium_generate(CortexKernelAiLiteRt GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  CortexKernelAiLiteRt PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/ai/litert/LiteRt.lime")

target_link_libraries(CortexKernelAiLiteRt PRIVATE CortexKernelCore)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    CortexKernelAiLiteRt COMMON_FRAMEWORK CortexKernelCore FRAMEWORKS
    CortexKernelCore)
endif()

target_compile_options(
  CortexKernelAiLiteRt
  PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
