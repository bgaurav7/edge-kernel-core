if(ANDROID)
  add_library(LiteKernelMemory SHARED MemoryImpl.cpp)
  # JNI: libLiteKernelMemory.so / System.loadLibrary("LiteKernelMemory")
  set_target_properties(LiteKernelMemory PROPERTIES OUTPUT_NAME
                                                      LiteKernelMemory)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  # Shared library + Swift generator produce a framework (Gluecodium calculator
  # pattern).
  add_library(LiteKernelMemory SHARED MemoryImpl.cpp)
else()
  add_library(LiteKernelMemory STATIC MemoryImpl.cpp)
endif()

# Match LITEKERNEL_GLUECODIUM_VERSION / CPM; Gradle resolves
# `com.here.gluecodium:gluecodium` from mavenLocal (see README).
set_target_properties(
  LiteKernelMemory PROPERTIES CXX_STANDARD ${LITEKERNEL_CXX_STANDARD}
                                GLUECODIUM_VERSION "${LITEKERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(LiteKernelMemory PROPERTIES GLUECODIUM_KOTLIN_PACKAGE
                                                      "io.github.bgaurav7")
endif()

gluecodium_generate(LiteKernelMemory GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  LiteKernelMemory PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/memory/Memory.lime")

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(
  LiteKernelMemory PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

target_link_libraries(LiteKernelMemory PRIVATE LiteKernelCore fmt::fmt)

# Swift MAIN_ONLY: common types (RefHolder, NativeBase, …) live in
# LiteKernelCore’s generated Swift.
if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    LiteKernelMemory COMMON_FRAMEWORK LiteKernelCore FRAMEWORKS
    LiteKernelCore)
endif()

# Android 15+ / 16 KB page-size devices (Play requirement): align ELF LOAD
# segments. See https://developer.android.com/guide/practices/page-sizes
if(ANDROID)
  target_link_options(LiteKernelMemory PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()
