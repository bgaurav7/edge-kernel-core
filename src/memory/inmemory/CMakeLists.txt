if(ANDROID)
  add_library(EdgeKernelMemory SHARED MemoryImpl.cpp)
  # JNI: libEdgeKernelMemory.so / System.loadLibrary("EdgeKernelMemory")
  set_target_properties(EdgeKernelMemory PROPERTIES OUTPUT_NAME
                                                      EdgeKernelMemory)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  # Shared library + Swift generator produce a framework (Gluecodium calculator
  # pattern).
  add_library(EdgeKernelMemory SHARED MemoryImpl.cpp)
else()
  add_library(EdgeKernelMemory STATIC MemoryImpl.cpp)
endif()

# Match EDGEKERNEL_GLUECODIUM_VERSION / CPM; Gradle resolves
# `com.here.gluecodium:gluecodium` from mavenLocal (see README).
set_target_properties(
  EdgeKernelMemory PROPERTIES CXX_STANDARD ${EDGEKERNEL_CXX_STANDARD}
                                GLUECODIUM_VERSION "${EDGEKERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(EdgeKernelMemory PROPERTIES GLUECODIUM_KOTLIN_PACKAGE
                                                      "io.github.bgaurav7")
endif()

gluecodium_generate(EdgeKernelMemory GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  EdgeKernelMemory PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/memory/Memory.lime")

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(
  EdgeKernelMemory PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

target_link_libraries(EdgeKernelMemory PRIVATE EdgeKernelCore fmt::fmt)

# Swift MAIN_ONLY: common types (RefHolder, NativeBase, …) live in
# EdgeKernelCore’s generated Swift.
if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    EdgeKernelMemory COMMON_FRAMEWORK EdgeKernelCore FRAMEWORKS
    EdgeKernelCore)
endif()

# Android 15+ / 16 KB page-size devices (Play requirement): align ELF LOAD
# segments. See https://developer.android.com/guide/practices/page-sizes
if(ANDROID)
  target_link_options(EdgeKernelMemory PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()
