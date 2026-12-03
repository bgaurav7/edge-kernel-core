option(EDGEKERNEL_WITH_LITERTLM "Enable LiteRT-LM text generation" ON)
option(EDGEKERNEL_LITERTLM_PREBUILT
       "Skip Bazel invocation from CMake and consume prebuilt LiteRT-LM outputs"
       OFF)

if(EDGEKERNEL_WITH_LITERTLM)
  find_program(RUSTC_EXECUTABLE rustc)
  if(NOT RUSTC_EXECUTABLE)
    message(
      FATAL_ERROR
        "rustc not found. LiteRT-LM requires Rust.\nInstall rustc or disable with -DEDGEKERNEL_WITH_LITERTLM=OFF")
  endif()
endif()

set(LITERT_THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../third_party")

if(EDGEKERNEL_WITH_LITERTLM)
  set(LITERT_LM_DIR "${LITERT_THIRD_PARTY_DIR}/litert_lm/LiteRT-LM-0.11.0")
  if(NOT EXISTS "${LITERT_LM_DIR}/WORKSPACE")
    message(FATAL_ERROR
            "LiteRT-LM source not found at ${LITERT_LM_DIR}. Run: make setup-deps")
  endif()

  # Removed legacy litert_cc_sdk + add_subdirectory wiring: LiteRT-LM now builds through Bazel.
  # Removed LITERTLM_TOOLCHAIN_ARGS legacy host prebuild shortcut; Bazel-only build.
  include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/LiteRtLmBazel.cmake")

  set(_edgekernel_litert_lm_detected_platform "MACOS")
  if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(_edgekernel_litert_lm_detected_platform "ANDROID")
  elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    if(CMAKE_OSX_SYSROOT MATCHES "iphonesimulator")
      set(_edgekernel_litert_lm_detected_platform "IOS_SIM")
    else()
      set(_edgekernel_litert_lm_detected_platform "IOS_DEVICE")
    endif()
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(_edgekernel_litert_lm_detected_platform "MACOS")
  endif()

  # Override for CI/troubleshooting. Valid values: MACOS, ANDROID, IOS_DEVICE, IOS_SIM.
  set(EDGEKERNEL_LITERTLM_PLATFORM
      "${_edgekernel_litert_lm_detected_platform}"
      CACHE STRING "LiteRT-LM build platform override (MACOS, ANDROID, IOS_DEVICE, IOS_SIM).")
  set(_edgekernel_litert_lm_valid_platforms MACOS ANDROID IOS_DEVICE IOS_SIM)
  list(FIND _edgekernel_litert_lm_valid_platforms "${EDGEKERNEL_LITERTLM_PLATFORM}" _edgekernel_litert_lm_platform_index)
  if(_edgekernel_litert_lm_platform_index EQUAL -1)
    message(FATAL_ERROR
            "Invalid EDGEKERNEL_LITERTLM_PLATFORM='${EDGEKERNEL_LITERTLM_PLATFORM}'. "
            "Expected one of: MACOS, ANDROID, IOS_DEVICE, IOS_SIM.")
  endif()

  setup_litert_lm("${EDGEKERNEL_LITERTLM_PLATFORM}")
endif()

if(EDGEKERNEL_LITERTLM_MACOS_METAL_GPU)
  if(NOT EDGEKERNEL_WITH_LITERTLM)
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_MACOS_METAL_GPU=ON requires EDGEKERNEL_WITH_LITERTLM=ON.")
  endif()
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_MACOS_METAL_GPU=ON is supported only on macOS hosts.")
  endif()
  if(NOT EDGEKERNEL_LITERTLM_PLATFORM STREQUAL "MACOS")
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_MACOS_METAL_GPU=ON requires EDGEKERNEL_LITERTLM_PLATFORM=MACOS.")
  endif()
endif()

# iOS Metal GPU: same physical option as macOS but gated on iOS platform.
# NOTE: As of LiteRT-LM 0.11.0, the iOS prebuilt libLiteRtMetalAccelerator.dylib
# ships with the correct arm64 architecture and is usable by third-party apps.
option(EDGEKERNEL_LITERTLM_IOS_METAL_GPU
       "Enable iOS LiteRT-LM GPU acceleration via Metal (requires correct prebuilt)" OFF)

if(EDGEKERNEL_LITERTLM_IOS_METAL_GPU)
  if(NOT EDGEKERNEL_WITH_LITERTLM)
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_IOS_METAL_GPU=ON requires EDGEKERNEL_WITH_LITERTLM=ON.")
  endif()
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_IOS_METAL_GPU=ON is supported only on iOS builds.")
  endif()
  if(NOT EDGEKERNEL_LITERTLM_PLATFORM STREQUAL "IOS_DEVICE" AND
     NOT EDGEKERNEL_LITERTLM_PLATFORM STREQUAL "IOS_SIM")
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_IOS_METAL_GPU=ON requires EDGEKERNEL_LITERTLM_PLATFORM=IOS_DEVICE or IOS_SIM.")
  endif()
endif()

set(LITERT_SOURCES LiteRtLmUtils.cpp LiteRtLmEmbedding.cpp LiteRtLmFactories.cpp
                   LiteRtLmChatCompletion.cpp LiteRtLmTextGeneration.cpp
                   LiteRtLmEnginePool.cpp
                   LiteRtLmBackendAdapter.cpp LiteRtLmEngineFallback.cpp)
if(EDGEKERNEL_WITH_LITERTLM)
  list(APPEND LITERT_SOURCES
       LiteRtLmEngine.cpp
       LiteRtLmBackendResolver.cpp
       LiteRtLmChatMapping.cpp
       LiteRtLmMultimodalMapping.cpp
       LiteRtLmConstraintMapping.cpp
       LiteRtLmStreamingContext.cpp
       LiteRtLmChatSession.cpp
       LiteRtLmModelFamily.cpp
       LiteRtLmModalityStripping.cpp
       LiteRtLmModelDefaults.cpp
       LiteRtLmResponsePostProcessor.cpp)

endif()

if(ANDROID OR CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(EdgeKernelAI SHARED ${LITERT_SOURCES})
  set_target_properties(EdgeKernelAI PROPERTIES OUTPUT_NAME EdgeKernelAI)
else()
  add_library(EdgeKernelAI STATIC ${LITERT_SOURCES})
endif()

set_target_properties(
  EdgeKernelAI
  PROPERTIES CXX_STANDARD ${EDGEKERNEL_CXX_STANDARD}
             GLUECODIUM_VERSION "${EDGEKERNEL_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(EdgeKernelAI
                        PROPERTIES GLUECODIUM_KOTLIN_PACKAGE "io.github.bgaurav7")
  target_link_options(EdgeKernelAI PRIVATE
                      "LINKER:-z,max-page-size=16384")
endif()

gluecodium_generate(EdgeKernelAI GENERATORS ${_gluecodium_generators}
                    MAIN_ONLY)

gluecodium_target_lime_sources(
  EdgeKernelAI PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../../idl/ai/litertlm/LiteRtLm.lime")

target_include_directories(EdgeKernelAI PRIVATE
                           "${CMAKE_CURRENT_LIST_DIR}")
if(EDGEKERNEL_WITH_LITERTLM)
  target_include_directories(EdgeKernelAI SYSTEM PRIVATE "${LITERT_LM_DIR}")
endif()

# EdgeKernelCore is PUBLIC (consumers need generated Gluecodium headers).
# EdgeKernelAiRuntime is PRIVATE on desktop: internal runtime headers must NOT
# propagate to SDK or app consumers. On mobile, Runtime compiles as OBJECT code
# linked only into Core — LiteRtLm uses include + dependency wiring here.
target_link_libraries(EdgeKernelAI PUBLIC EdgeKernelCore)
if(EDGEKERNEL_RUNTIME_IS_MOBILE)
  target_include_directories(
    EdgeKernelAI
    PRIVATE $<TARGET_PROPERTY:EdgeKernelAiRuntime,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:EdgeKernelAiRuntime,INCLUDE_DIRECTORIES>)
  add_dependencies(EdgeKernelAI EdgeKernelAiRuntime
                   EdgeKernelCore.gluecodium.generate)
else()
  target_link_libraries(EdgeKernelAI PRIVATE EdgeKernelAiRuntime)
endif()

if(TARGET nlohmann_json::nlohmann_json)
  get_target_property(_edgekernel_json_include_dirs nlohmann_json::nlohmann_json
                      INTERFACE_INCLUDE_DIRECTORIES)
  target_include_directories(EdgeKernelAI SYSTEM PRIVATE
                             ${_edgekernel_json_include_dirs})
endif()

if(EDGEKERNEL_WITH_LITERTLM)
  if(NOT TARGET litert_lm)
    message(FATAL_ERROR
            "EDGEKERNEL_WITH_LITERTLM=ON but LiteRT-LM target 'litert_lm' was not created.")
  endif()
  # Bazel-pinned protobuf/nlohmann must precede Homebrew headers (from absl via AiRuntime).
  set(_edgekernel_litert_bazel_workspace "${LITERT_LM_DIR}/bazel-LiteRT-LM-0.11.0")
  target_include_directories(
    EdgeKernelAI SYSTEM BEFORE
    PRIVATE
      "${_edgekernel_litert_bazel_workspace}/external/com_google_protobuf/src"
      "${_edgekernel_litert_bazel_workspace}/external/nlohmann_json/include")
  add_dependencies(EdgeKernelAI litert_lm)
  target_link_libraries(EdgeKernelAI PRIVATE litert_lm)
  target_compile_options(EdgeKernelAI PRIVATE
                         -Wno-error=deprecated-literal-operator)
  target_compile_definitions(EdgeKernelAI PRIVATE EDGEKERNEL_WITH_LITERTLM=1)
  target_compile_definitions(EdgeKernelCore PRIVATE EDGEKERNEL_WITH_LITERTLM=1)
  if(ANDROID OR CMAKE_GENERATOR STREQUAL "Xcode")
    target_compile_definitions(EdgeKernelAI PRIVATE EDGEKERNEL_LITERTLM_SHARED=1)
  endif()
endif()

if(EDGEKERNEL_LITERTLM_MACOS_METAL_GPU)
  find_library(METAL_FRAMEWORK Metal)
  find_library(FOUNDATION_FRAMEWORK Foundation)
  if(NOT METAL_FRAMEWORK OR NOT FOUNDATION_FRAMEWORK)
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_MACOS_METAL_GPU=ON requires Metal and Foundation frameworks.")
  endif()
  target_link_libraries(EdgeKernelAI PRIVATE ${METAL_FRAMEWORK}
                                                    ${FOUNDATION_FRAMEWORK})
  target_compile_definitions(EdgeKernelAI
                             PRIVATE EDGEKERNEL_LITERTLM_MACOS_METAL_GPU=1)
endif()

if(EDGEKERNEL_LITERTLM_IOS_METAL_GPU)
  find_library(METAL_FRAMEWORK Metal)
  find_library(FOUNDATION_FRAMEWORK Foundation)
  if(NOT METAL_FRAMEWORK OR NOT FOUNDATION_FRAMEWORK)
    message(FATAL_ERROR
            "EDGEKERNEL_LITERTLM_IOS_METAL_GPU=ON requires Metal and Foundation frameworks.")
  endif()
  target_link_libraries(EdgeKernelAI PRIVATE ${METAL_FRAMEWORK}
                                                    ${FOUNDATION_FRAMEWORK})
  target_compile_definitions(EdgeKernelAI
                             PRIVATE EDGEKERNEL_LITERTLM_IOS_METAL_GPU=1)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    EdgeKernelAI COMMON_FRAMEWORK EdgeKernelCore FRAMEWORKS
    EdgeKernelCore)
endif()

target_compile_options(
  EdgeKernelAI
  PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
