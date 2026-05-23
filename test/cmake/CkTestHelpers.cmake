# Shared helpers for CortexKernel test executables (included from test/CMakeLists.txt).

function(ck_test_common_compile_options target)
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

function(ck_test_apply_lib_warnings libs)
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
    endforeach()
  elseif(MSVC)
    foreach(_lib IN LISTS libs)
      target_compile_options(${_lib} PUBLIC /W4 /WX)
    endforeach()
  endif()
endfunction()

function(ck_test_apply_sanitizers target libs)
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

function(ck_test_apply_coverage target libs)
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

function(ck_test_standard_definitions target)
  if(NOT DEFINED CK_TEST_ROOT_DIR)
    message(FATAL_ERROR "CK_TEST_ROOT_DIR must be set before ck_test_standard_definitions")
  endif()
  target_compile_definitions(
    ${target}
    PRIVATE
      "CK_EXPECTED_VERSION=\"${_CK_EXPECTED_REPO_VERSION}\""
      "CK_TEST_FIXTURES_DIR=\"${CK_TEST_ROOT_DIR}/../samples/shared/datasets/fixtures\""
  )
endfunction()
