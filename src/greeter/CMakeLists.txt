if(ANDROID)
  add_library(CortexKernelGreeter SHARED GreeterImpl.cpp)
  # JNI: libCortexKernelGreeter.so / System.loadLibrary("CortexKernelGreeter")
  set_target_properties(CortexKernelGreeter PROPERTIES OUTPUT_NAME
                                                       CortexKernelGreeter)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  # Shared library + Swift generator produce a framework (Gluecodium calculator
  # pattern).
  add_library(CortexKernelGreeter SHARED GreeterImpl.cpp)
else()
  add_library(CortexKernelGreeter STATIC GreeterImpl.cpp)
endif()

# Match CORTEX_KERNEL_GLUECODIUM_VERSION / CPM; Gradle resolves
# `com.here.gluecodium:gluecodium` from mavenLocal (see README).
set_target_properties(
  CortexKernelGreeter
  PROPERTIES CXX_STANDARD ${CORTEX_KERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${CORTEX_KERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(CortexKernelGreeter PROPERTIES GLUECODIUM_KOTLIN_PACKAGE
                                                       "com.cortexswarm")
endif()

gluecodium_generate(CortexKernelGreeter GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  CortexKernelGreeter PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/greeter/Greeter.lime")

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(
  CortexKernelGreeter PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

target_link_libraries(CortexKernelGreeter PRIVATE CortexKernel fmt::fmt)

# Swift MAIN_ONLY: common types (RefHolder, NativeBase, …) live in
# CortexKernel’s generated Swift.
if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(CortexKernelGreeter COMMON_FRAMEWORK
                                    CortexKernel FRAMEWORKS CortexKernel)
endif()

# Android 15+ / 16 KB page-size devices (Play requirement): align ELF LOAD
# segments. See https://developer.android.com/guide/practices/page-sizes
if(ANDROID)
  target_link_options(CortexKernelGreeter PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()
