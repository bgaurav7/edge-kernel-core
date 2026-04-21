if(ANDROID)
  add_library(CortexKernelConnectorsLiteRT SHARED LiteRTConnector.cpp)
  set_target_properties(CortexKernelConnectorsLiteRT PROPERTIES CXX_STANDARD 17
                                                               OUTPUT_NAME CortexKernelConnectorsLiteRT)
  target_compile_options(CortexKernelConnectorsLiteRT PUBLIC
                         "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
  target_link_options(CortexKernelConnectorsLiteRT PRIVATE "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelConnectorsLiteRT SHARED LiteRTConnector.cpp)
  set_target_properties(CortexKernelConnectorsLiteRT PROPERTIES CXX_STANDARD 17)
  target_compile_options(CortexKernelConnectorsLiteRT PUBLIC
                         "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
else()
  add_library(CortexKernelConnectorsLiteRT STATIC LiteRTConnector.cpp)
  set_target_properties(CortexKernelConnectorsLiteRT PROPERTIES CXX_STANDARD 17)
  target_compile_options(CortexKernelConnectorsLiteRT PUBLIC
                         "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
endif()

set_target_properties(CortexKernelConnectorsLiteRT PROPERTIES GLUECODIUM_VERSION "14.1.1"
                                                              CXX_STANDARD 17)

gluecodium_generate(CortexKernelConnectorsLiteRT GENERATORS ${_gluecodium_generators} MAIN_ONLY)

gluecodium_target_lime_sources(
  CortexKernelConnectorsLiteRT PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../lime/connectors/litert/LiteRT.lime")

target_link_libraries(CortexKernelConnectorsLiteRT PRIVATE CortexKernel fmt::fmt)

if(ANDROID)
  set_target_properties(
    CortexKernelConnectorsLiteRT
    PROPERTIES GLUECODIUM_JAVA_NONNULL_ANNOTATION "androidx.annotation.NonNull"
               GLUECODIUM_JAVA_NULLABLE_ANNOTATION "androidx.annotation.Nullable"
               GLUECODIUM_JAVA_PACKAGE "com.cortexswarm")
endif()

target_compile_options(
  CortexKernelConnectorsLiteRT PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

if(ANDROID)
  target_link_options(CortexKernelConnectorsLiteRT PRIVATE "LINKER:-z,max-page-size=16384")
endif()
