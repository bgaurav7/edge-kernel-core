include_guard(GLOBAL)

function(setup_litert_lm PLATFORM)
  if(TARGET litert_lm)
    return()
  endif()

  set(_valid_platforms MACOS ANDROID IOS_DEVICE IOS_SIM)
  list(FIND _valid_platforms "${PLATFORM}" _platform_index)
  if(_platform_index EQUAL -1)
    message(FATAL_ERROR
            "setup_litert_lm(PLATFORM): unsupported PLATFORM='${PLATFORM}'.")
  endif()

  get_filename_component(_cortexkernel_root
                         "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  set(_litert_lm_src_dir
      "${_cortexkernel_root}/third_party/litert_lm/LiteRT-LM-0.10.2")
  if(NOT EXISTS "${_litert_lm_src_dir}/WORKSPACE")
    message(FATAL_ERROR
            "LiteRT-LM source not found at ${_litert_lm_src_dir}. Run: make setup-deps ai litert")
  endif()

  find_program(_BAZEL_EXECUTABLE NAMES bazelisk bazel)
  if(NOT _BAZEL_EXECUTABLE)
    message(FATAL_ERROR
            "bazelisk/bazel not found on PATH. Install Bazel 7.6.1 compatible tooling.")
  endif()

  set(_bazel_target "//runtime/engine:litert_lm_lib")
  set(_bazel_args build)

  if(PLATFORM STREQUAL "ANDROID")
    if(NOT DEFINED ENV{ANDROID_NDK_HOME} OR "$ENV{ANDROID_NDK_HOME}" STREQUAL "")
      message(FATAL_ERROR
              "ANDROID_NDK_HOME must be set for Android LiteRT-LM Bazel builds.")
    endif()
    list(APPEND _bazel_args --config=android_arm64)
    set(_bazel_out_prefix "bazel-out/arm64-v8a-opt/bin")
    set(_bazel_env "${CMAKE_COMMAND}" -E env "ANDROID_NDK_HOME=$ENV{ANDROID_NDK_HOME}")
  elseif(PLATFORM STREQUAL "IOS_DEVICE")
    list(APPEND _bazel_args --config=ios_arm64)
    set(_bazel_out_prefix "bazel-out/ios_arm64-opt/bin")
    set(_bazel_env "${CMAKE_COMMAND}" -E env)
  elseif(PLATFORM STREQUAL "IOS_SIM")
    list(APPEND _bazel_args --config=ios_sim_arm64)
    set(_bazel_out_prefix "bazel-out/ios_sim_arm64-opt/bin")
    set(_bazel_env "${CMAKE_COMMAND}" -E env)
  else()
    set(_bazel_out_prefix "bazel-out/darwin_arm64-opt/bin")
    set(_bazel_env "${CMAKE_COMMAND}" -E env)
  endif()

  list(APPEND _bazel_args "${_bazel_target}")

  execute_process(
    COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" ${_bazel_args}
    WORKING_DIRECTORY "${_litert_lm_src_dir}"
    RESULT_VARIABLE _bazel_build_result)
  if(NOT _bazel_build_result EQUAL 0)
    message(FATAL_ERROR "Bazel build failed for LiteRT-LM (${PLATFORM}).")
  endif()

  set(_litert_lm_archive
      "${_litert_lm_src_dir}/${_bazel_out_prefix}/runtime/engine/liblitert_lm_lib.a")
  if(NOT EXISTS "${_litert_lm_archive}")
    message(FATAL_ERROR
            "Expected LiteRT-LM archive missing after Bazel build: ${_litert_lm_archive}")
  endif()

  execute_process(
    COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" cquery --output=files
            "deps(${_bazel_target})"
    WORKING_DIRECTORY "${_litert_lm_src_dir}"
    RESULT_VARIABLE _bazel_cquery_result
    OUTPUT_VARIABLE _bazel_dep_files
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT _bazel_cquery_result EQUAL 0)
    message(FATAL_ERROR
            "Bazel cquery failed while collecting LiteRT-LM transitive archives.")
  endif()

  string(REPLACE "\n" ";" _dep_file_list "${_bazel_dep_files}")
  set(_litert_lm_transitive_archives)
  foreach(_dep_file IN LISTS _dep_file_list)
    if(_dep_file MATCHES "\\.a$")
      if(_dep_file MATCHES "^bazel-out/" OR _dep_file MATCHES "^external/")
        list(APPEND _litert_lm_transitive_archives "${_litert_lm_src_dir}/${_dep_file}")
      endif()
    endif()
  endforeach()

  list(REMOVE_ITEM _litert_lm_transitive_archives "${_litert_lm_archive}")
  list(REMOVE_DUPLICATES _litert_lm_transitive_archives)

  set(_bazel_execroot "${_litert_lm_src_dir}/bazel-LiteRT-LM-0.10.2")
  set(_litert_lm_interface_includes
      "${_litert_lm_src_dir}/runtime/engine"
      "${_litert_lm_src_dir}"
      "${_bazel_execroot}"
      "${_bazel_execroot}/external"
      "${_bazel_execroot}/external/com_google_absl"
      "${_bazel_execroot}/external/com_google_protobuf/src"
      "${_bazel_execroot}/external/com_googlesource_code_re2"
      "${_bazel_execroot}/external/org_tensorflow")

  add_library(litert_lm STATIC IMPORTED GLOBAL)
  set_target_properties(
    litert_lm
    PROPERTIES IMPORTED_LOCATION "${_litert_lm_archive}"
               INTERFACE_INCLUDE_DIRECTORIES "${_litert_lm_interface_includes}"
               INTERFACE_LINK_LIBRARIES "${_litert_lm_transitive_archives}")
endfunction()
