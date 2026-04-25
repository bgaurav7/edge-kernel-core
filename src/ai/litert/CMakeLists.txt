option(CORTEX_KERNEL_WITH_LITERT_LM "Enable LiteRT-LM text generation" ON)

if(CORTEX_KERNEL_WITH_LITERT_LM)
  find_program(RUSTC_EXECUTABLE rustc)
  if(NOT RUSTC_EXECUTABLE)
    message(
      FATAL_ERROR
        "rustc not found. LiteRT-LM requires Rust.\nInstall rustc or disable with -DCORTEX_KERNEL_WITH_LITERT_LM=OFF")
  endif()
endif()

set(LITERT_THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../third_party")
set(LITERT_SDK_DIR "${LITERT_THIRD_PARTY_DIR}/litert/litert_cc_sdk/litert_cc_sdk")
set(LITERT_SDK_BUILD_DIR "${LITERT_SDK_DIR}/litert_cc_sdk_build")
if(EXISTS "${LITERT_SDK_DIR}/CMakeLists.txt")
  add_subdirectory("${LITERT_SDK_DIR}" "${LITERT_SDK_BUILD_DIR}" EXCLUDE_FROM_ALL)
else()
  message(WARNING "LiteRT cc_sdk not found at ${LITERT_SDK_DIR}; embedding backend will be unavailable.")
endif()

if(CORTEX_KERNEL_WITH_LITERT_LM)
  set(LITERT_LM_DIR "${LITERT_THIRD_PARTY_DIR}/litert_lm/LiteRT-LM-0.10.2")
  set(LITERT_LM_BUILD_DIR "${CMAKE_BINARY_DIR}/litert_lm_build")
  foreach(STALE_SYMLINK protoc protoc-gen-upb protoc-gen-upbdefs)
    if(EXISTS "${LITERT_LM_BUILD_DIR}/${STALE_SYMLINK}")
      file(REMOVE "${LITERT_LM_BUILD_DIR}/${STALE_SYMLINK}")
    endif()
  endforeach()
  if(EXISTS "${LITERT_LM_DIR}/CMakeLists.txt")
    if(APPLE)
      # protobuf.cmake uses ${LITERTLM_TOOLCHAIN_ARGS} to forward flags to nested
      # ExternalProjects, but prebuild only receives the expanded -D flags, not the
      # variable itself. Self-embed the propagation so prebuild re-exports the value.
      set(_cf_flag "-DCMAKE_EXE_LINKER_FLAGS=-Wl,-framework,CoreFoundation")
      set(LITERTLM_TOOLCHAIN_ARGS
          "${_cf_flag}"
          "-DLITERTLM_TOOLCHAIN_ARGS=${_cf_flag}")
      if(DEFINED ENV{LDFLAGS} AND NOT "$ENV{LDFLAGS}" STREQUAL "")
        set(ENV{LDFLAGS} "-framework CoreFoundation $ENV{LDFLAGS}")
      else()
        set(ENV{LDFLAGS} "-framework CoreFoundation")
      endif()
    endif()
    add_subdirectory("${LITERT_LM_DIR}" "${LITERT_LM_BUILD_DIR}" EXCLUDE_FROM_ALL)
  else()
    message(FATAL_ERROR
            "LiteRT-LM source not found at ${LITERT_LM_DIR}. Run: make setup-deps")
  endif()
  # Skip flatbuffers shim alias here; some toolchains expose flatbuffers::flatbuffers as ALIAS already.
endif()

set(LITERT_SOURCES LiteRtUtils.cpp LiteRtEmbeddingSession.cpp LiteRtEmbedding.cpp)
if(CORTEX_KERNEL_WITH_LITERT_LM)
  list(APPEND LITERT_SOURCES LiteRtEngine.cpp LiteRtChatCompletion.cpp
       LiteRtTextGeneration.cpp)
endif()

if(ANDROID OR CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelAiLiteRt SHARED ${LITERT_SOURCES})
  set_target_properties(CortexKernelAiLiteRt PROPERTIES OUTPUT_NAME CortexKernelAiLiteRt)
else()
  add_library(CortexKernelAiLiteRt STATIC ${LITERT_SOURCES})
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
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/ai/litert/LiteRt.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/ai/litert/LiteRtSettings.lime")

target_include_directories(CortexKernelAiLiteRt PRIVATE
                           "${CMAKE_CURRENT_LIST_DIR}"
                           "${LITERT_SDK_DIR}/include"
                           "${LITERT_SDK_BUILD_DIR}")
if(CORTEX_KERNEL_WITH_LITERT_LM)
  target_include_directories(CortexKernelAiLiteRt PRIVATE "${LITERT_LM_DIR}")
endif()

target_link_libraries(CortexKernelAiLiteRt PRIVATE CortexKernelCore)

if(TARGET litert_cc_api)
  target_link_libraries(CortexKernelAiLiteRt PRIVATE $<BUILD_INTERFACE:litert_cc_api>)
endif()
if(CORTEX_KERNEL_WITH_LITERT_LM)
  if(NOT TARGET litert_lm)
    message(FATAL_ERROR
            "CORTEX_KERNEL_WITH_LITERT_LM=ON but LiteRT-LM target 'litert_lm' was not created.")
  endif()
  add_dependencies(CortexKernelAiLiteRt litert_lm)
  target_compile_definitions(CortexKernelAiLiteRt PRIVATE CORTEX_WITH_LITERT_LM=1)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    CortexKernelAiLiteRt COMMON_FRAMEWORK CortexKernelCore FRAMEWORKS
    CortexKernelCore)
endif()

target_compile_options(
  CortexKernelAiLiteRt
  PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
