include_guard(GLOBAL)

function(setup_litert_lm PLATFORM)
  if(TARGET litert_lm)
    return()
  endif()

  set(_valid_platforms "MACOS" "ANDROID" "IOS_DEVICE" "IOS_SIM")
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
            "LiteRT-LM source not found at ${_litert_lm_src_dir}. Run: make setup-deps ai litertlm")
  endif()

  # Stable Bazel workspace symlink: .../LiteRT-LM-x.y.z/bazel-LiteRT-LM-x.y.z -> execroot
  get_filename_component(_litert_lm_ws_dirname "${_litert_lm_src_dir}" NAME)
  set(_litert_lm_bazel_workspace "${_litert_lm_src_dir}/bazel-${_litert_lm_ws_dirname}")

  find_program(_BAZEL_EXECUTABLE NAMES bazelisk bazel)
  if(NOT _BAZEL_EXECUTABLE)
    message(FATAL_ERROR
            "bazelisk/bazel not found on PATH. Install Bazel 7.6.1 compatible tooling.")
  endif()

  find_program(_LITERT_LM_PYTHON3 NAMES python3 python)
  if(NOT _LITERT_LM_PYTHON3)
    message(FATAL_ERROR "python3 not found; required to parse Bazel aquery link line.")
  endif()

  set(_bazel_targets "//runtime/engine:litert_lm_lib")
  set(_bazel_args
      build
      --compilation_mode=opt
      --strip=always
      --announce_rc)

  # Risk 4: Validate Android NDK path/layout/version before any Bazel invocation.
  if(PLATFORM STREQUAL "ANDROID")
    if(NOT DEFINED ENV{ANDROID_NDK_HOME} OR "$ENV{ANDROID_NDK_HOME}" STREQUAL "")
      message(FATAL_ERROR
              "ANDROID_NDK_HOME must be set for Android LiteRT-LM Bazel builds.")
    endif()
    set(_android_ndk_home "$ENV{ANDROID_NDK_HOME}")
    if(NOT IS_DIRECTORY "${_android_ndk_home}")
      message(FATAL_ERROR "ANDROID_NDK_HOME directory does not exist: ${_android_ndk_home}")
    endif()
    if(NOT EXISTS "${_android_ndk_home}/README.md")
      message(FATAL_ERROR
              "ANDROID_NDK_HOME does not look like a valid NDK root (missing README.md): "
              "${_android_ndk_home}")
    endif()
    if(NOT EXISTS "${_android_ndk_home}/source.properties")
      message(FATAL_ERROR
              "ANDROID_NDK_HOME does not contain source.properties: ${_android_ndk_home}")
    endif()
    file(READ "${_android_ndk_home}/source.properties" _android_ndk_props)
    string(REGEX MATCH "Pkg\\.Revision[ \t]*=[ \t]*([0-9]+(\\.[0-9]+)*)" _ndk_rev_match
                 "${_android_ndk_props}")
    if(NOT _ndk_rev_match)
      message(FATAL_ERROR
              "Failed to read Pkg.Revision from ${_android_ndk_home}/source.properties")
    endif()
    set(_android_ndk_version "${CMAKE_MATCH_1}")
    string(REGEX MATCH "^([0-9]+)" _android_ndk_major_match "${_android_ndk_version}")
    if(NOT _android_ndk_major_match)
      message(FATAL_ERROR
              "Failed to parse Android NDK major version from '${_android_ndk_version}'")
    endif()
    set(_android_ndk_major "${CMAKE_MATCH_1}")
    if(_android_ndk_major LESS 28)
      message(FATAL_ERROR
              "LiteRT-LM requires Android NDK r28b or newer. Found: ${_android_ndk_version}. "
              "Set ANDROID_NDK_HOME correctly.")
    endif()
    list(APPEND _bazel_args --config=android_arm64)
    set(_bazel_out_prefix "bazel-out/arm64-v8a-opt/bin")
    set(_bazel_env "${CMAKE_COMMAND}" -E env "ANDROID_NDK_HOME=${_android_ndk_home}")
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

  if(PLATFORM STREQUAL "MACOS" AND CK_LITERT_MACOS_METAL_GPU)
    # Build the macOS GPU dylib alongside LiteRT-LM so Metal-backed delegate
    # artifacts are present in the Bazel output tree used by this integration.
    list(APPEND _bazel_targets "//tflite/delegates/gpu:tensorflow_lite_gpu_dylib")
    message(STATUS "LiteRT-LM: enabling macOS GPU delegate artifact build")
  endif()

  list(APPEND _bazel_args ${_bazel_targets})

  set(_litert_lm_build_config_h
      "${_litert_lm_src_dir}/${_bazel_out_prefix}/external/litert/litert/build_common/build_config.h")
  # Never create directories under .../LiteRT-LM-*/bazel-out: Bazel must own bazel-out as a symlink
  # into the output base. A real directory tree here prevents the symlink and leaves CMake -I paths
  # in the workspace empty while headers exist only under the execroot.
  if(EXISTS "${_litert_lm_src_dir}/bazel-out" AND CMAKE_HOST_UNIX)
    execute_process(COMMAND test -L "${_litert_lm_src_dir}/bazel-out"
                    RESULT_VARIABLE _litert_lm_bazel_out_symlink_rc)
    if(NOT _litert_lm_bazel_out_symlink_rc EQUAL 0)
      message(
        FATAL_ERROR
          "LiteRT-LM: '${_litert_lm_src_dir}/bazel-out' exists but is not a symlink (often from a stale CMake-created tree). "
          "Remove it and reconfigure:\n"
          "  rm -rf \"${_litert_lm_src_dir}/bazel-out\"")
    endif()
  endif()
  set_source_files_properties("${_litert_lm_build_config_h}" PROPERTIES GENERATED TRUE)

  # Risk 2: Move Bazel build from configure-time execute_process to build-time custom command/target.
  set(_litert_lm_archive
      "${_litert_lm_src_dir}/${_bazel_out_prefix}/runtime/engine/liblitert_lm_lib.a")
  add_custom_command(
    OUTPUT "${_litert_lm_archive}" "${_litert_lm_build_config_h}"
    COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" ${_bazel_args}
    DEPENDS "${_litert_lm_src_dir}/WORKSPACE" "${_litert_lm_src_dir}/.bazelrc"
    WORKING_DIRECTORY "${_litert_lm_src_dir}"
    COMMENT "Building LiteRT-LM via Bazel (${PLATFORM})"
    VERBATIM)

  if(NOT TARGET litert_lm_bazel_build)
    add_custom_target(litert_lm_bazel_build DEPENDS "${_litert_lm_archive}")
  endif()

  if(NOT TARGET litert_lm_bazel_clean)
    add_custom_target(
      litert_lm_bazel_clean
      COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" clean
      WORKING_DIRECTORY "${_litert_lm_src_dir}"
      COMMENT "Cleaning LiteRT-LM Bazel outputs"
      VERBATIM)
  endif()

  set(_litert_lm_link_frag
      "${CMAKE_CURRENT_BINARY_DIR}/LitertLmLinkInterface_${PLATFORM}.cmake")
  set(_litert_lm_aquery_extra_args)
  set(CK_LITERT_LM_EXTRA_ARCHIVES
      ""
      CACHE STRING
            "Semicolon-separated additional LiteRT-LM static archives to link.")

  set(_litert_lm_cache_dir "${CMAKE_BINARY_DIR}/litert_lm_cache")
  file(MAKE_DIRECTORY "${_litert_lm_cache_dir}")
  string(JOIN " " _litert_lm_bazel_args_for_key ${_bazel_args})
  string(
    SHA256 _litert_lm_aquery_cache_key
           "${PLATFORM};${_bazel_targets};${_litert_lm_bazel_args_for_key};${_BAZEL_EXECUTABLE}")
  set(_litert_lm_aquery_cache "${_litert_lm_cache_dir}/litert_lm_aquery_${_litert_lm_aquery_cache_key}.json")
  if(NOT EXISTS "${_litert_lm_aquery_cache}")
    execute_process(
      COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" aquery --output=jsonproto
              "mnemonic(\"CppLink\", //runtime/engine:litert_lm_main)" ${_litert_lm_aquery_extra_args}
      WORKING_DIRECTORY "${_litert_lm_src_dir}"
      RESULT_VARIABLE _litert_lm_aquery_rc
      OUTPUT_VARIABLE _litert_lm_aquery_out
      ERROR_VARIABLE _litert_lm_aquery_err)
    if(NOT _litert_lm_aquery_rc EQUAL 0)
      message(FATAL_ERROR "LiteRT-LM: bazel aquery failed:\n${_litert_lm_aquery_err}")
    endif()
    file(WRITE "${_litert_lm_aquery_cache}" "${_litert_lm_aquery_out}")
  endif()

  set(_litert_lm_extract_py "${CMAKE_CURRENT_BINARY_DIR}/LitertLmExtractLink.py")
  file(WRITE "${_litert_lm_extract_py}" [=====[
import glob
import json
import os
import re
import sys


def resolve(src_root: str, path: str) -> str:
    if not path.startswith("bazel-out/"):
        return path
    full = os.path.join(src_root, path)
    if os.path.exists(full):
        return full
    match = re.match(r"bazel-out/([^/]+)/bin/(.+)$", path)
    if not match:
        return full
    cfg, rel = match.groups()
    if "-exec-" in cfg:
        return full
    candidates = glob.glob(os.path.join(src_root, "bazel-out", f"{cfg}-exec-*", "bin", rel))
    if not candidates:
        return full
    return sorted(candidates)[0]


def esc_cmake(value: str) -> str:
    return value.replace("\\", "\\\\").replace('"', '\\"')


def write_cmake(out_path: str, items: list[str], options: list[str]) -> None:
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("set(LITERT_LM_INTERFACE_LINK_ITEMS\n")
        for item in items:
            f.write(f'  "{esc_cmake(item)}"\n')
        f.write(")\n")
        f.write("set(LITERT_LM_INTERFACE_LINK_OPTIONS\n")
        for opt in options:
            f.write(f'  "{esc_cmake(opt)}"\n')
        f.write(")\n")


def main() -> None:
    src_root = sys.argv[1]
    aquery_path = sys.argv[2]
    out_path = sys.argv[3]
    with open(aquery_path, "r", encoding="utf-8") as f:
        payload = json.load(f)
    actions = payload.get("actions", [])
    if not actions:
        raise SystemExit("No CppLink actions found in aquery output.")

    argv = []
    for action in actions:
        selected = False
        for output in action.get("outputIds", []):
            if "litert_lm_main" in str(output):
                selected = True
                break
        for output in action.get("outputs", []):
            if "litert_lm_main" in str(output.get("path", "")):
                selected = True
                break
        if selected and action.get("arguments"):
            argv = action["arguments"]
            break
    if not argv and actions[0].get("arguments"):
        argv = actions[0]["arguments"]
    if not argv:
        raise SystemExit("No link arguments found in selected CppLink action.")
    items: list[str] = []
    options: list[str] = []
    bazel_cfg = "darwin_arm64-opt"
    gemma_lib_dir = None
    for scan in argv:
        if isinstance(scan, str) and scan.startswith("-Lbazel-out/"):
            match = re.match(r"-Lbazel-out/([^/]+)/bin/", scan)
            if match:
                bazel_cfg = match.group(1)
                break
        if isinstance(scan, str) and scan.startswith("bazel-out/") and "/bin/" in scan:
            match = re.match(r"bazel-out/([^/]+)/bin/", scan)
            if match:
                bazel_cfg = match.group(1)
                break

    def solib_rpath(loader_token: str) -> str:
        if "_solib_darwin_arm64/" not in loader_token:
            return ""
        suffix = loader_token.split("_solib_darwin_arm64/", 1)[1]
        rel = f"bazel-out/{bazel_cfg}/bin/_solib_darwin_arm64/{suffix}"
        return resolve(src_root, rel)

    i = 0
    while i < len(argv):
        arg = argv[i]
        if arg == "-o" and i + 1 < len(argv):
            i += 2
            continue
        if arg == "-framework" and i + 1 < len(argv):
            options.append("-Wl,-framework," + argv[i + 1])
            i += 2
            continue
        if arg == "-Wl,-rpath,@loader_path" and gemma_lib_dir:
            options.append("-Wl,-rpath," + gemma_lib_dir)
            i += 1
            continue
        if (
            arg == "-Xlinker"
            and i + 3 < len(argv)
            and argv[i + 1] == "-rpath"
            and argv[i + 2] == "-Xlinker"
            and argv[i + 3].startswith("@loader_path")
        ):
            resolved_rpath = solib_rpath(argv[i + 3])
            if resolved_rpath:
                options.append("-Wl,-rpath," + resolved_rpath)
            i += 4
            continue
        if arg == "-Xlinker" and i + 1 < len(argv):
            options.extend(["-Xlinker", argv[i + 1]])
            i += 2
            continue
        if arg.startswith("-Wl,-force_load,"):
            rel = arg[len("-Wl,-force_load,") :]
            items.append("-Wl,-force_load," + resolve(src_root, rel))
            i += 1
            continue
        if arg.startswith("-L"):
            search_path = arg[2:]
            if search_path.startswith("bazel-out/"):
                resolved_search_path = resolve(src_root, search_path)
                items.append("-L" + resolved_search_path)
                if "_solib_darwin_arm64" in search_path and gemma_lib_dir is None:
                    gemma_lib_dir = resolved_search_path
            else:
                items.append(arg)
            i += 1
            continue
        if arg.startswith("-l") and len(arg) > 2:
            items.append(arg)
            i += 1
            continue
        if re.fullmatch(r"(bazel-out/.+|external/.+)\.(a|lo)", arg):
            items.append(resolve(src_root, arg))
            i += 1
            continue
        if arg.startswith("-Wl,"):
            options.append(arg)
            i += 1
            continue
        if arg.startswith("@loader_path"):
            i += 1
            continue
        i += 1

    write_cmake(out_path, items, options)


if __name__ == "__main__":
    main()
]=====])
  execute_process(
    COMMAND "${_LITERT_LM_PYTHON3}" "${_litert_lm_extract_py}" "${_litert_lm_src_dir}"
            "${_litert_lm_aquery_cache}" "${_litert_lm_link_frag}"
    RESULT_VARIABLE _litert_lm_extract_rc
    OUTPUT_VARIABLE _litert_lm_extract_out
    ERROR_VARIABLE _litert_lm_extract_err)
  if(NOT _litert_lm_extract_rc EQUAL 0)
    message(
      FATAL_ERROR
        "LiteRT-LM: failed to extract Bazel link line for litert_lm_main.\n${_litert_lm_extract_err}")
  endif()
  include("${_litert_lm_link_frag}")

  if(CK_LITERT_LM_EXTRA_ARCHIVES)
    foreach(_extra_archive IN LISTS CK_LITERT_LM_EXTRA_ARCHIVES)
      if(NOT IS_ABSOLUTE "${_extra_archive}")
        message(FATAL_ERROR
                "CK_LITERT_LM_EXTRA_ARCHIVES entries must be absolute paths. Got: "
                "${_extra_archive}")
      endif()
      if(NOT EXISTS "${_extra_archive}")
        message(FATAL_ERROR
                "CK_LITERT_LM_EXTRA_ARCHIVES entry not found: ${_extra_archive}")
      endif()
      list(APPEND LITERT_LM_INTERFACE_LINK_ITEMS "${_extra_archive}")
    endforeach()
  endif()

  list(REMOVE_DUPLICATES LITERT_LM_INTERFACE_LINK_ITEMS)
  list(REMOVE_DUPLICATES LITERT_LM_INTERFACE_LINK_OPTIONS)
  list(LENGTH LITERT_LM_INTERFACE_LINK_ITEMS _litert_lm_link_item_count)
  message(STATUS "LiteRT-LM: ${PLATFORM} link surface has ${_litert_lm_link_item_count} "
                 "INTERFACE_LINK_ITEMS (from Bazel aquery)")

  set(_litert_lm_bazel_bin_include "${_litert_lm_src_dir}/${_bazel_out_prefix}")
  set(_litert_lm_exec_root_cache "${_litert_lm_cache_dir}/execution_root.txt")
  if(NOT DEFINED CK_BAZEL_EXEC_ROOT)
    if(EXISTS "${_litert_lm_exec_root_cache}")
      file(READ "${_litert_lm_exec_root_cache}" _litert_lm_exec_root_from_cache)
      string(STRIP "${_litert_lm_exec_root_from_cache}" _litert_lm_exec_root_from_cache)
      if(_litert_lm_exec_root_from_cache)
        set(CK_BAZEL_EXEC_ROOT "${_litert_lm_exec_root_from_cache}" CACHE INTERNAL
                                                                                 "Cached Bazel execution_root")
      endif()
    endif()
    if(NOT DEFINED CK_BAZEL_EXEC_ROOT)
      execute_process(
        COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" info execution_root
        WORKING_DIRECTORY "${_litert_lm_src_dir}"
        RESULT_VARIABLE _litert_lm_exec_root_rc
        OUTPUT_VARIABLE _litert_lm_exec_root
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
      if(_litert_lm_exec_root_rc EQUAL 0 AND _litert_lm_exec_root)
        set(CK_BAZEL_EXEC_ROOT "${_litert_lm_exec_root}" CACHE INTERNAL
                                                          "Cached Bazel execution_root")
        file(WRITE "${_litert_lm_exec_root_cache}" "${_litert_lm_exec_root}\n")
      endif()
    endif()
  endif()

  set(_litert_lm_interface_includes "${_litert_lm_src_dir}")
  if(DEFINED CK_BAZEL_EXEC_ROOT AND IS_DIRECTORY "${CK_BAZEL_EXEC_ROOT}/external")
    foreach(_litert_lm_ext_tail IN ITEMS com_google_absl
                                       com_google_protobuf/src
                                       com_googlesource_code_re2
                                       minizip
                                       nlohmann_json/include
                                       sentencepiece
                                       tokenizers_cpp
                                       zlib
                                       org_tensorflow
                                       litert)
      set(_litert_lm_ext_inc "${CK_BAZEL_EXEC_ROOT}/external/${_litert_lm_ext_tail}")
      if(IS_DIRECTORY "${_litert_lm_ext_inc}")
        list(APPEND _litert_lm_interface_includes "${_litert_lm_ext_inc}")
      endif()
    endforeach()
  endif()
  list(REMOVE_DUPLICATES _litert_lm_interface_includes)
  set(_litert_lm_generated_include_flags
      "-I${_litert_lm_bazel_bin_include}"
      "-I${_litert_lm_bazel_bin_include}/external/litert")

  add_library(litert_lm STATIC IMPORTED GLOBAL)
  set_target_properties(
    litert_lm
    PROPERTIES IMPORTED_LOCATION "${_litert_lm_archive}"
               INTERFACE_INCLUDE_DIRECTORIES "${_litert_lm_interface_includes}"
               INTERFACE_COMPILE_OPTIONS "${_litert_lm_generated_include_flags}"
               INTERFACE_LINK_LIBRARIES "${LITERT_LM_INTERFACE_LINK_ITEMS}"
               INTERFACE_LINK_OPTIONS "${LITERT_LM_INTERFACE_LINK_OPTIONS}")
  set_property(TARGET litert_lm APPEND PROPERTY INTERFACE_SOURCES "${_litert_lm_build_config_h}")
  add_dependencies(litert_lm litert_lm_bazel_build)
endfunction()
