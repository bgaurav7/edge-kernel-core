# Shared helpers for LiteKernel test executables (included from test/CMakeLists.txt).

function(litekernel_test_common_compile_options target)
  if(TEST_INSTALLED_VERSION)
    return()
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    target_compile_options(
      ${target}
      PRIVATE -Wall
              -Wpedantic
              -Wextra
              -Werror
              -Wno-unused-parameter
              -Wno-sign-compare)
  elseif(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX)
    target_compile_definitions(${target} PUBLIC DOCTEST_CONFIG_USE_STD_HEADERS)
  endif()
endfunction()

function(litekernel_test_apply_lib_warnings libs)
  if(TEST_INSTALLED_VERSION)
    return()
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    foreach(_lib IN LISTS libs)
      target_compile_options(
        ${_lib}
        PUBLIC -Wall
               -Wpedantic
               -Wextra
               -Werror
               -Wno-unused-parameter
               -Wno-sign-compare)
      # GCC reports a false free-nonheap-object when it inlines vector copies.
      if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(${_lib} PUBLIC -Wno-error=free-nonheap-object)
      endif()
    endforeach()
  elseif(MSVC)
    foreach(_lib IN LISTS libs)
      target_compile_options(${_lib} PUBLIC /W4 /WX)
    endforeach()
  endif()
endfunction()

function(litekernel_test_apply_sanitizers target libs)
  if(NOT ENABLE_SANITIZERS OR TEST_INSTALLED_VERSION)
    return()
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(_san_flags -fno-omit-frame-pointer -g)
    foreach(_lib IN LISTS libs)
      target_compile_options(${_lib} PUBLIC ${_san_flags})
      target_link_options(${_lib} PUBLIC)
    endforeach()
    target_compile_options(${target} PRIVATE ${_san_flags})
    target_link_options(${target} PRIVATE)
  endif()
endfunction()

function(litekernel_test_apply_coverage target libs)
  if(NOT ENABLE_TEST_COVERAGE OR TEST_INSTALLED_VERSION)
    return()
  endif()
  foreach(_lib IN LISTS libs)
    target_compile_options(${_lib} PUBLIC -O0 -g -fprofile-arcs -ftest-coverage)
    target_link_options(${_lib} PUBLIC -fprofile-arcs -ftest-coverage)
  endforeach()
  target_compile_options(${target} PRIVATE -O0 -g -fprofile-arcs -ftest-coverage)
  target_link_options(${target} PRIVATE -fprofile-arcs -ftest-coverage)
endfunction()

function(litekernel_test_standard_definitions target)
  if(NOT DEFINED LITEKERNEL_TEST_ROOT_DIR)
    message(FATAL_ERROR "LITEKERNEL_TEST_ROOT_DIR must be set before litekernel_test_standard_definitions")
  endif()
  target_compile_definitions(
    ${target}
    PRIVATE
      "LITEKERNEL_EXPECTED_VERSION=\"${_LITEKERNEL_EXPECTED_REPO_VERSION}\""
      "LITEKERNEL_TEST_FIXTURES_DIR=\"${LITEKERNEL_TEST_ROOT_DIR}/../samples/shared/datasets/fixtures\""
  )
endfunction()

# Match LiteKernelAI: Bazel protobuf headers must precede Homebrew.
function(litekernel_test_apply_litert_lm_compile_options target)
  if(NOT LITEKERNEL_WITH_LITERTLM OR TEST_INSTALLED_VERSION)
    return()
  endif()
  set(_litekernel_litert_lm_dir "${LITEKERNEL_TEST_ROOT_DIR}/../third_party/litert_lm/LiteRT-LM-0.11.0")
  set(_litekernel_litert_bazel_workspace "${_litekernel_litert_lm_dir}/bazel-LiteRT-LM-0.11.0")
  target_include_directories(${target} SYSTEM PRIVATE "${_litekernel_litert_lm_dir}")
  # BEFORE: must precede Homebrew absl (-isystem /opt/homebrew/include).
  target_include_directories(
    ${target} SYSTEM BEFORE
    PRIVATE
      "${_litekernel_litert_bazel_workspace}/external/com_google_protobuf/src"
      "${_litekernel_litert_bazel_workspace}/external/nlohmann_json/include")
  target_compile_options(${target} PRIVATE -Wno-error=deprecated-literal-operator)
endfunction()
