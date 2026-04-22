if(ANDROID)
  add_library(CortexKernel SHARED kernel/CortexKernelImpl.cpp)
  target_link_options(CortexKernel PRIVATE "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernel SHARED kernel/CortexKernelImpl.cpp)
else()
  add_library(CortexKernel STATIC kernel/CortexKernelImpl.cpp)
endif()

set_target_properties(
  CortexKernel
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(
    CortexKernel PROPERTIES OUTPUT_NAME CortexKernel GLUECODIUM_KOTLIN_PACKAGE
                                                     "com.cortexswarm")
endif()

# Full generation: Gluecodium COMMON + Kernel Lime. CortexKernelMemory / AILiteRT
# use MAIN_ONLY and link this target.
gluecodium_generate(CortexKernel GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(
  CortexKernel PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../idl/kernel/Kernel.lime")

target_compile_options(
  CortexKernel PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
