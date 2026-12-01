cmake_minimum_required(VERSION 3.14...3.22)

project(LiteKernelIntegrationTests LANGUAGES CXX)

add_executable(
  ${PROJECT_NAME}
  main.cpp
  core_memory_flow.cpp
  memory_ai_flow.cpp
  full_pipeline.cpp
  gluecodium_boundary.cpp
  litertlm/MultimodalIntegrationTest.cpp
  litertlm/EngineCreationFallbackTest.cpp)

# These use LiteRT-LM types that only exist when LITEKERNEL_WITH_LITERTLM is ON.
if(LITEKERNEL_WITH_LITERTLM)
  target_sources(
    ${PROJECT_NAME}
    PRIVATE litertlm/LiteRtLmEnginePoolIntegrationTest.cpp
            litertlm/ChatCompletionIntegrationTest.cpp
            litertlm/StreamingIntegrationTest.cpp
            litertlm/ToolCallingIntegrationTest.cpp
            litertlm/SessionReuseTest.cpp
            litertlm/TextGenerationIntegrationTest.cpp
            litertlm/BudgetGuardIntegrationTest.cpp)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE doctest::doctest ${_LITEKERNEL_TEST_LIBS})

set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 17)

target_include_directories(
  ${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
                          "${CMAKE_CURRENT_LIST_DIR}/..")

target_compile_definitions(
  ${PROJECT_NAME}
  PRIVATE "LITEKERNEL_EXPECTED_VERSION=\"${_LITEKERNEL_EXPECTED_REPO_VERSION}\"")

if(NOT TEST_INSTALLED_VERSION)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES
                                              "GNU")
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
              -Wno-c++20-designator # LiteRtLmEnginePoolConfig{.x=y} used as
                                    # C++17 Clang extension
    )
  elseif(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /WX)
    target_compile_definitions(${PROJECT_NAME}
                               PUBLIC DOCTEST_CONFIG_USE_STD_HEADERS)
  endif()
endif()

if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(${PROJECT_NAME})
endif()
