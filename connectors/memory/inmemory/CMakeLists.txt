if(ANDROID)
  add_library(CortexKernelMemory SHARED MemoryImpl.cpp)
  # JNI: libCortexKernelMemory.so / System.loadLibrary("CortexKernelMemory")
  set_target_properties(CortexKernelMemory PROPERTIES OUTPUT_NAME
                                                       CortexKernelMemory)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  # Shared library + Swift generator produce a framework (Gluecodium calculator
  # pattern).
  add_library(CortexKernelMemory SHARED MemoryImpl.cpp)
else()
  add_library(CortexKernelMemory STATIC MemoryImpl.cpp)
endif()

# Match CORTEX_KERNEL_GLUECODIUM_VERSION / CPM; Gradle resolves
# `com.here.gluecodium:gluecodium` from mavenLocal (see README).
set_target_properties(
  CortexKernelMemory
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(CortexKernelMemory PROPERTIES GLUECODIUM_KOTLIN_PACKAGE
                                                       "com.cortexswarm")
endif()

gluecodium_generate(CortexKernelMemory GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  CortexKernelMemory PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/connectors/memory/inmemory/Memory.lime")

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(
  CortexKernelMemory PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

target_link_libraries(CortexKernelMemory PRIVATE CortexKernel fmt::fmt)

# Swift MAIN_ONLY: common types (RefHolder, NativeBase, …) live in
# CortexKernel’s generated Swift.
if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(CortexKernelMemory COMMON_FRAMEWORK
                                    CortexKernel FRAMEWORKS CortexKernel)
endif()

# Android 15+ / 16 KB page-size devices (Play requirement): align ELF LOAD
# segments. See https://developer.android.com/guide/practices/page-sizes
if(ANDROID)
  target_link_options(CortexKernelMemory PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()
