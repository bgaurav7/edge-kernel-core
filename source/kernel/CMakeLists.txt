if(ANDROID)
  add_library(CortexKernel SHARED CortexKernelImpl.cpp)
  set_target_properties(CortexKernel PROPERTIES OUTPUT_NAME CortexKernel CXX_STANDARD 17)
  target_compile_options(CortexKernel PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
  target_link_options(CortexKernel PRIVATE "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernel SHARED CortexKernelImpl.cpp)
  set_target_properties(CortexKernel PROPERTIES CXX_STANDARD 17)
  target_compile_options(CortexKernel PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
else()
  add_library(CortexKernel STATIC CortexKernelImpl.cpp)
  set_target_properties(CortexKernel PROPERTIES CXX_STANDARD 17)
  target_compile_options(CortexKernel PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
endif()

set_target_properties(CortexKernel PROPERTIES GLUECODIUM_VERSION "14.1.1" CXX_STANDARD 17)

if(ANDROID)
  set_target_properties(CortexKernel PROPERTIES GLUECODIUM_KOTLIN_PACKAGE "com.cortexswarm")
endif()

# Full generation: Gluecodium COMMON + Kernel Lime. CortexKernelGreeter / LiteRT use MAIN_ONLY and link this target.
gluecodium_generate(CortexKernel GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(
  CortexKernel PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../../lime/kernel/Kernel.lime")

target_link_libraries(CortexKernel PRIVATE fmt::fmt)

target_compile_options(CortexKernel PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
