cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKernelTests LANGUAGES CXX)

# ---- Options ----

option(ENABLE_TEST_COVERAGE "Enable test coverage" OFF)
option(ENABLE_SANITIZERS
       "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(TEST_INSTALLED_VERSION "Test the version found by find_package" OFF)
option(CK_WITH_LITERTLM "Enable LiteRT-LM engine tests (requires real model)"
       ON)

# --- Import tools ----

include(../cmake/tools.cmake)

# ---- Dependencies ----

include(../cmake/CPM.cmake)

cpmaddpackage("gh:doctest/doctest@2.5.2")
cpmaddpackage("gh:TheLartians/Format.cmake@1.7.3")

if(TEST_INSTALLED_VERSION)
  # Same install prefix for all three (cmake --install …). Order matches
  # dependency chain.
  find_package(CortexKernelCore REQUIRED)
  find_package(CortexKernelMemory REQUIRED)
  find_package(CortexKernelAiLiteRtLm REQUIRED)
else()
  # CortexKernelCore: full Gluecodium; CortexKernelMemory +
  # CortexKernelAiLiteRtLm: MAIN_ONLY, link CortexKernelCore.
  cpmaddpackage(NAME CortexKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()

# Single source of truth for semver: root project(VERSION …) in
# ../CMakeLists.txt (keep on one line as shown).
file(READ "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
     _cortexkernel_root_cmakelists)
if(NOT _cortexkernel_root_cmakelists MATCHES
   "VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
  message(
    FATAL_ERROR
      "Could not parse semantic VERSION from ${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
  )
endif()
set(_CK_EXPECTED_REPO_VERSION "${CMAKE_MATCH_1}")

# In-tree native targets (same order as link line: primary → Memory → LiteRT).
set(_CK_TEST_LIBS CortexKernelCore CortexKernelMemory CortexKernelAiLiteRtLm)

# ---- Create binary ----

add_executable(
  ${PROJECT_NAME}
  ${CMAKE_CURRENT_SOURCE_DIR}/memory/inmemory/memory.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/kernel/kernel.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmGpuBackendTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmGpuHealthStateTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmMultimodalMappingTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmBackendCompatibilityTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmTextGenerationTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmChatSessionCancelTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ConnectorFactoryTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ContentPartBuilderTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ErrorMessagesTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ChatCompletionContractTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/TextGenerationContractTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/LiteRtLmMultimodalAcceleratorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE doctest::doctest CortexKernel::CortexKernelCore
            CortexKernel::CortexKernelMemory
            CortexKernel::CortexKernelAiLiteRtLm)
else()
  target_link_libraries(${PROJECT_NAME} PRIVATE doctest::doctest
                                                ${_CK_TEST_LIBS})
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 20)
target_include_directories(
  ${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/ai/litertlm"
                          "${CMAKE_CURRENT_SOURCE_DIR}")

target_compile_definitions(
  ${PROJECT_NAME}
  PRIVATE
    "CK_EXPECTED_VERSION=\"${_CK_EXPECTED_REPO_VERSION}\""
    "CK_TEST_FIXTURES_DIR=\"${CMAKE_CURRENT_LIST_DIR}/../samples/shared/datasets/fixtures\""
)

if(CK_WITH_LITERTLM)
  target_compile_definitions(${PROJECT_NAME} PRIVATE CK_WITH_LITERTLM=1)
  target_link_libraries(${PROJECT_NAME} PRIVATE litert_lm)
  # LiteRtLmChatCompletionComponentTest uses litert::lm::Engine and LiteRT-LM
  # internal types that only exist when CK_WITH_LITERTLM is ON.
  target_sources(
    ${PROJECT_NAME}
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmChatCompletionComponentTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmEngineCreationTierTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmBackendResolverTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmModalityStrippingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmModelFamilyTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmModelDefaultsTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmResponsePostProcessorTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmChatMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmConnectorTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmConstraintMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmEnginePoolTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmEngineTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmHistoryTrackerTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmStreamingContextTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmToolMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmTokenEstimatorTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmHistoryTruncatorTest.cpp
  )
endif()

# Warnings: same bar on in-tree libraries and the test executable.
if(NOT TEST_INSTALLED_VERSION)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES
                                              "GNU")
    foreach(_lib IN LISTS _CK_TEST_LIBS)
      target_compile_options(
        ${_lib}
        PUBLIC -Wall
               -Wpedantic
               -Wextra
               -Werror
               -Wno-unused-parameter # Gluecodium JNI: _jinstance unused by JNI
                                     # convention
               -Wno-sign-compare # Gluecodium common: JniCallbackErrorChecking
                                 # int/size_t loop
      )
    endforeach()
    target_compile_options(
      ${PROJECT_NAME}
      PRIVATE -Wall
              -Wpedantic
              -Wextra
              -Werror
              -Wno-unused-parameter # Gluecodium JNI: _jinstance unused by JNI
                                    # convention
              -Wno-sign-compare # Gluecodium common: JniCallbackErrorChecking
                                # int/size_t loop
    )
  elseif(MSVC)
    foreach(_lib IN LISTS _CK_TEST_LIBS)
      target_compile_options(${_lib} PUBLIC /W4 /WX)
    endforeach()
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /WX)
    target_compile_definitions(${PROJECT_NAME}
                               PUBLIC DOCTEST_CONFIG_USE_STD_HEADERS)
  endif()
endif()

# ---- Add CortexKernelTests ----

enable_testing()

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(${PROJECT_NAME})
endif()

# Sanitizers: UBSan on in-tree libraries and the unit test binary. ASan is
# excluded: the prebuilt LiteRT-LM static library uses absl internally with a
# negative-offset control-byte layout that is incompatible with ASan's redzone
# allocator, producing false heap-buffer-overflow reports that cannot be
# suppressed at runtime.  UBSan does not intercept the global allocator and is
# safe to use with prebuilt third-party libraries. Integration test binary flags
# are applied after add_subdirectory(integration).
if(ENABLE_SANITIZERS AND NOT TEST_INSTALLED_VERSION)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES
                                              "GNU")
    set(_san_flags -fsanitize=undefined -fno-omit-frame-pointer -g)
    foreach(_lib IN LISTS _CK_TEST_LIBS)
      target_compile_options(${_lib} PUBLIC ${_san_flags})
      target_link_options(${_lib} PUBLIC -fsanitize=undefined)
    endforeach()
    target_compile_options(${PROJECT_NAME} PRIVATE ${_san_flags})
    target_link_options(${PROJECT_NAME} PRIVATE -fsanitize=undefined)
  endif()
endif()

# Code coverage: instrument libraries and the test driver.
if(ENABLE_TEST_COVERAGE AND NOT TEST_INSTALLED_VERSION)
  foreach(_lib IN LISTS _CK_TEST_LIBS)
    target_compile_options(${_lib} PUBLIC -O0 -g -fprofile-arcs -ftest-coverage)
    target_link_options(${_lib} PUBLIC -fprofile-arcs -ftest-coverage)
  endforeach()
  target_compile_options(${PROJECT_NAME} PRIVATE -O0 -g -fprofile-arcs
                                                 -ftest-coverage)
  target_link_options(${PROJECT_NAME} PRIVATE -fprofile-arcs -ftest-coverage)
endif()

# ---- Integration tests ----

add_subdirectory(integration)

if(CK_WITH_LITERTLM)
  target_compile_definitions(CortexKernelIntegrationTests
                             PRIVATE CK_WITH_LITERTLM=1)
  # Integration tests include LiteRT-LM internal headers directly; link
  # litert_lm so its INTERFACE_COMPILE_OPTIONS (-isystem paths) propagate to the
  # test binary.
  target_link_libraries(CortexKernelIntegrationTests PRIVATE litert_lm)
endif()

if(ENABLE_SANITIZERS AND NOT TEST_INSTALLED_VERSION)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES
                                              "GNU")
    target_compile_options(
      CortexKernelIntegrationTests PRIVATE -fsanitize=undefined
                                           -fno-omit-frame-pointer -g)
    target_link_options(CortexKernelIntegrationTests PRIVATE
                        -fsanitize=undefined)
  endif()
endif()

if(ENABLE_TEST_COVERAGE AND NOT TEST_INSTALLED_VERSION)
  target_compile_options(CortexKernelIntegrationTests
                         PRIVATE -O0 -g -fprofile-arcs -ftest-coverage)
  target_link_options(CortexKernelIntegrationTests PRIVATE -fprofile-arcs
                      -ftest-coverage)
endif()

# ---- EdgeMMEval quality benchmark — separate from unit/integration tests ----
# Run with: make test-edgemmeval

if(CK_WITH_LITERTLM)
  add_executable(CortexKernelEdgeMMEvalTests edgemmeval/main.cpp
                                             edgemmeval/EdgeMMEvalTest.cpp)

  target_include_directories(
    CortexKernelEdgeMMEvalTests
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/testutil
            ${CMAKE_CURRENT_SOURCE_DIR}/edgemmeval)

  target_link_libraries(CortexKernelEdgeMMEvalTests
                        PRIVATE doctest::doctest ${_CK_TEST_LIBS} litert_lm)

  target_compile_definitions(CortexKernelEdgeMMEvalTests
                             PRIVATE CK_WITH_LITERTLM=1)
  set_target_properties(CortexKernelEdgeMMEvalTests PROPERTIES CXX_STANDARD 20)

  if(NOT TEST_INSTALLED_VERSION)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES
                                                "GNU")
      target_compile_options(
        CortexKernelEdgeMMEvalTests
        PRIVATE -Wall
                -Wpedantic
                -Wextra
                -Werror
                -Wno-unused-parameter
                -Wno-sign-compare
                -Wno-old-style-cast)
    elseif(MSVC)
      target_compile_options(CortexKernelEdgeMMEvalTests PRIVATE /W4 /WX)
      target_compile_definitions(CortexKernelEdgeMMEvalTests
                                 PUBLIC DOCTEST_CONFIG_USE_STD_HEADERS)
    endif()
  endif()

  # UBSan only — ASan excluded (same reason as other test targets)
  if(ENABLE_SANITIZERS AND NOT TEST_INSTALLED_VERSION)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES
                                                "GNU")
      target_compile_options(
        CortexKernelEdgeMMEvalTests PRIVATE -fsanitize=undefined
                                            -fno-omit-frame-pointer -g)
      target_link_options(CortexKernelEdgeMMEvalTests PRIVATE
                          -fsanitize=undefined)
    endif()
  endif()

  if(NOT CMAKE_CROSSCOMPILING)
    add_test(
      NAME EdgeMMEvalTests
      COMMAND CortexKernelEdgeMMEvalTests
      WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(EdgeMMEvalTests PROPERTIES LABELS "edgemmeval")
  endif()
endif()
