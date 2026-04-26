option(CK_WITH_LITERT "Enable LiteRT-LM text generation" ON)

if(CK_WITH_LITERT)
  find_program(RUSTC_EXECUTABLE rustc)
  if(NOT RUSTC_EXECUTABLE)
    message(
      FATAL_ERROR
        "rustc not found. LiteRT-LM requires Rust.\nInstall rustc or disable with -DCK_WITH_LITERT=OFF")
  endif()
endif()

set(LITERT_THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../third_party")

if(CK_WITH_LITERT)
  set(LITERT_LM_DIR "${LITERT_THIRD_PARTY_DIR}/litert_lm/LiteRT-LM-0.10.2")
  if(NOT EXISTS "${LITERT_LM_DIR}/WORKSPACE")
    message(FATAL_ERROR
            "LiteRT-LM source not found at ${LITERT_LM_DIR}. Run: make setup-deps")
  endif()

  # Removed legacy litert_cc_sdk + add_subdirectory wiring: LiteRT-LM now builds through Bazel.
  # Removed LITERTLM_TOOLCHAIN_ARGS/CORTEXKERNEL_LITERTLM_HOST_PREBUILD hack: no patch-based prebuild path.
  include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/LiteRtLmBazel.cmake")

  set(CK_LITERT_LM_PLATFORM "MACOS")
  if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(CK_LITERT_LM_PLATFORM "ANDROID")
  elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    if(CMAKE_OSX_SYSROOT MATCHES "iphonesimulator")
      set(CK_LITERT_LM_PLATFORM "IOS_SIM")
    else()
      set(CK_LITERT_LM_PLATFORM "IOS_DEVICE")
    endif()
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(CK_LITERT_LM_PLATFORM "MACOS")
  endif()

  setup_litert_lm("${CK_LITERT_LM_PLATFORM}")
endif()

set(LITERT_SOURCES LiteRtUtils.cpp LiteRtEmbeddingSession.cpp LiteRtEmbedding.cpp)
if(CK_WITH_LITERT)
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
                           "${CMAKE_CURRENT_LIST_DIR}")
if(CK_WITH_LITERT)
  target_include_directories(CortexKernelAiLiteRt PRIVATE "${LITERT_LM_DIR}")
endif()

target_link_libraries(CortexKernelAiLiteRt PRIVATE CortexKernelCore)

if(CK_WITH_LITERT)
  if(NOT TARGET litert_lm)
    message(FATAL_ERROR
            "CK_WITH_LITERT=ON but LiteRT-LM target 'litert_lm' was not created.")
  endif()
  add_dependencies(CortexKernelAiLiteRt litert_lm)
  target_link_libraries(CortexKernelAiLiteRt PRIVATE litert_lm)
  target_compile_definitions(CortexKernelAiLiteRt PRIVATE CK_WITH_LITERT=1)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  gluecodium_target_link_frameworks(
    CortexKernelAiLiteRt COMMON_FRAMEWORK CortexKernelCore FRAMEWORKS
    CortexKernelCore)
endif()

target_compile_options(
  CortexKernelAiLiteRt
  PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
