if(ANDROID)
  add_library(CortexKernelCore SHARED kernel/CortexKernelImpl.cpp)
  target_link_options(CortexKernelCore PRIVATE "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelCore SHARED kernel/CortexKernelImpl.cpp)
else()
  add_library(CortexKernelCore STATIC kernel/CortexKernelImpl.cpp)
endif()

set_target_properties(
  CortexKernelCore
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(
    CortexKernelCore
    PROPERTIES OUTPUT_NAME CortexKernelCore GLUECODIUM_KOTLIN_PACKAGE
                                    "com.cortexswarm")
endif()

# Full generation: Gluecodium COMMON + Kernel Lime. CortexKernelMemory / AILiteRT
# use MAIN_ONLY and link this target.
gluecodium_generate(CortexKernelCore GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(
  CortexKernelCore PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../../idl/kernel/Kernel.lime")

target_compile_options(
  CortexKernelCore PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
