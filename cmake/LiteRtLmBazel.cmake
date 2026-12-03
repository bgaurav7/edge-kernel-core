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

  get_filename_component(_edgekernel_root
                         "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  set(_litert_lm_src_dir
      "${_edgekernel_root}/third_party/litert_lm/LiteRT-LM-0.11.0")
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

  set(_bazel_targets "//runtime/engine:litert_lm_lib" "//runtime/engine:litert_lm_main")
  option(EDGEKERNEL_LITERTLM_DEBUG "Enable verbose LiteRT-LM Bazel bridge diagnostics" OFF)
  set(_bazel_args
      build
      --compilation_mode=opt
      --strip=always
      --announce_rc)
  # Newer macOS refuses to load stripped Rust proc-macro dylibs ("mis-aligned
  # LINKEDIT string pool"), so do not strip host-side Rust builds.
  set(_edgekernel_exec_rust_flag
      "--@rules_rust//rust/settings:extra_exec_rustc_flag=-Cstrip=none")
  list(APPEND _bazel_args ${_edgekernel_exec_rust_flag})

  # Risk 4: Validate Android NDK path/layout/version before any Bazel invocation.
  if(PLATFORM STREQUAL "ANDROID")
    if(NOT DEFINED ENV{ANDROID_NDK_HOME} OR "$ENV{ANDROID_NDK_HOME}" STREQUAL "")
      # Gradle/AGP passes the NDK via -DANDROID_NDK or -DCMAKE_ANDROID_NDK; accept either.
      if(DEFINED CMAKE_ANDROID_NDK AND NOT CMAKE_ANDROID_NDK STREQUAL "")
        set(ENV{ANDROID_NDK_HOME} "${CMAKE_ANDROID_NDK}")
      elseif(DEFINED ANDROID_NDK AND NOT ANDROID_NDK STREQUAL "")
        set(ENV{ANDROID_NDK_HOME} "${ANDROID_NDK}")
      else()
        message(FATAL_ERROR
                "ANDROID_NDK_HOME must be set for Android LiteRT-LM Bazel builds.")
      endif()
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
    if(DEFINED CMAKE_ANDROID_ARCH_ABI)
      set(_edgekernel_android_abi "${CMAKE_ANDROID_ARCH_ABI}")
    else()
      set(_edgekernel_android_abi "arm64-v8a")
    endif()
    if(_edgekernel_android_abi STREQUAL "arm64-v8a")
      set(_edgekernel_android_bazel_config "android_arm64")
      set(_bazel_out_prefix "bazel-out/arm64-v8a-opt/bin")
      set(_edgekernel_android_target_arch "aarch64")
    elseif(_edgekernel_android_abi STREQUAL "x86_64")
      set(_edgekernel_android_bazel_config "android_x86_64")
      set(_bazel_out_prefix "bazel-out/x86_64-opt/bin")
      set(_edgekernel_android_target_arch "x86_64")
    else()
      message(FATAL_ERROR
              "Unsupported CMAKE_ANDROID_ARCH_ABI='${_edgekernel_android_abi}' for LiteRT-LM Bazel bridge.")
    endif()
    set(_edgekernel_android_api_level "")
    if(DEFINED CMAKE_ANDROID_API AND CMAKE_ANDROID_API MATCHES "^[0-9]+$")
      set(_edgekernel_android_api_level "${CMAKE_ANDROID_API}")
    elseif(DEFINED ANDROID_PLATFORM_LEVEL AND ANDROID_PLATFORM_LEVEL MATCHES "^[0-9]+$")
      set(_edgekernel_android_api_level "${ANDROID_PLATFORM_LEVEL}")
    else()
      set(_edgekernel_android_api_level "24")
    endif()
    set(_edgekernel_android_target_triple "${_edgekernel_android_target_arch}-linux-android${_edgekernel_android_api_level}")
    list(APPEND _bazel_args --config=${_edgekernel_android_bazel_config})
    list(APPEND _bazel_args --copt=--target=${_edgekernel_android_target_triple})
    list(APPEND _bazel_args --cxxopt=--target=${_edgekernel_android_target_triple})
    list(APPEND _bazel_args --linkopt=--target=${_edgekernel_android_target_triple})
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

  # Note: the Metal GPU delegate (libLiteRtMetalAccelerator.dylib) is shipped as
  # a prebuilt in prebuilt/macos_arm64/ and does NOT need to be built via Bazel.
  # At runtime, DYLD_LIBRARY_PATH points to the prebuilt dir so dlopen finds it.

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
        STATUS
          "LiteRT-LM: removing stale non-symlink '${_litert_lm_src_dir}/bazel-out' so Bazel can recreate it.")
      file(REMOVE_RECURSE "${_litert_lm_src_dir}/bazel-out")
    endif()
  endif()
  set_source_files_properties("${_litert_lm_build_config_h}" PROPERTIES GENERATED TRUE)

  # Risk 2: Move Bazel build from configure-time execute_process to build-time custom command/target.
  set(_litert_lm_archive
      "${_litert_lm_src_dir}/${_bazel_out_prefix}/runtime/engine/liblitert_lm_lib.a")
  if(EDGEKERNEL_LITERTLM_PREBUILT)
    if(NOT EXISTS "${_litert_lm_archive}")
      message(STATUS
        "LiteRT-LM: prebuilt archive not yet present at ${_litert_lm_archive} — "
        "expected to be built before link step.")
    endif()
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
  set(_litert_lm_aquery_json
      "${CMAKE_CURRENT_BINARY_DIR}/LitertLmAquery_${PLATFORM}.json")
  set(_litert_lm_aquery_extra_args)
  list(APPEND _litert_lm_aquery_extra_args ${_edgekernel_exec_rust_flag})
  if(PLATFORM STREQUAL "ANDROID")
    list(APPEND _litert_lm_aquery_extra_args --config=${_edgekernel_android_bazel_config})
    list(APPEND _litert_lm_aquery_extra_args --copt=--target=${_edgekernel_android_target_triple})
    list(APPEND _litert_lm_aquery_extra_args --cxxopt=--target=${_edgekernel_android_target_triple})
    list(APPEND _litert_lm_aquery_extra_args --linkopt=--target=${_edgekernel_android_target_triple})
  elseif(PLATFORM STREQUAL "IOS_DEVICE")
    list(APPEND _litert_lm_aquery_extra_args --config=ios_arm64)
  elseif(PLATFORM STREQUAL "IOS_SIM")
    list(APPEND _litert_lm_aquery_extra_args --config=ios_sim_arm64)
  endif()
  set(EDGEKERNEL_LITERTLM_EXTRA_ARCHIVES
      ""
      CACHE STRING
            "Semicolon-separated additional LiteRT-LM static archives to link.")

  set(_litert_lm_extract_py "${CMAKE_CURRENT_BINARY_DIR}/LitertLmExtractLink.py")
  file(WRITE "${_litert_lm_extract_py}" [=====[
import glob
import json
import os
import re
import sys


def resolve(src_root: str, path: str, expected_cfg: str) -> str:
    if not path.startswith("bazel-out/"):
        return path
    full = os.path.join(src_root, path)
    if os.path.exists(full):
        return full
    match = re.match(r"bazel-out/([^/]+)/bin/(.+)$", path)
    if not match:
        return full
    cfg, rel = match.groups()
    # Prefer the target platform config inferred by CMake/Bazel args when the
    # aquery link line leaks host-config paths.
    if expected_cfg and cfg != expected_cfg:
        expected_full = os.path.join(src_root, "bazel-out", expected_cfg, "bin", rel)
        if os.path.exists(expected_full):
            return expected_full
    if "-exec-" in cfg:
        return full
    candidates = glob.glob(os.path.join(src_root, "bazel-out", f"{cfg}-exec-*", "bin", rel))
    if not candidates and expected_cfg:
        candidates = glob.glob(
            os.path.join(src_root, "bazel-out", f"{expected_cfg}-exec-*", "bin", rel)
        )
    if not candidates:
        return full
    return sorted(candidates)[0]


def esc_cmake(value: str) -> str:
    return value.replace("\\", "\\\\").replace('"', '\\"')


def write_cmake(out_path: str, items: list[str], options: list[str]) -> None:
    chunks = ["set(LITERT_LM_INTERFACE_LINK_ITEMS\n"]
    for item in items:
        chunks.append(f'  "{esc_cmake(item)}"\n')
    chunks.append(")\n")
    chunks.append("set(LITERT_LM_INTERFACE_LINK_OPTIONS\n")
    for opt in options:
        chunks.append(f'  "{esc_cmake(opt)}"\n')
    chunks.append(")\n")
    payload = "".join(chunks)
    if os.path.exists(out_path):
        with open(out_path, "r", encoding="utf-8") as f:
            if f.read() == payload:
                return
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(payload)


def main() -> None:
    src_root = sys.argv[1]
    aquery_path = sys.argv[2]
    out_path = sys.argv[3]
    expected_cfg = sys.argv[4] if len(sys.argv) > 4 else ""
    exec_root = sys.argv[5] if len(sys.argv) > 5 else ""
    cfg_match = re.match(r"bazel-out/([^/]+)/bin/?$", expected_cfg)
    if cfg_match:
        expected_cfg = cfg_match.group(1)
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
    bazel_cfg = expected_cfg if expected_cfg else "darwin_arm64-opt"
    solib_dir_token = None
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
    for scan in argv:
        if not isinstance(scan, str):
            continue
        solib_match = re.search(r"_solib_[^/]+", scan)
        if solib_match:
            solib_dir_token = solib_match.group(0)
            break

    def solib_rpath(loader_token: str) -> str:
        if not solib_dir_token:
            return ""
        marker = f"{solib_dir_token}/"
        if marker not in loader_token:
            return ""
        suffix = loader_token.split(marker, 1)[1]
        rel = f"bazel-out/{bazel_cfg}/bin/{solib_dir_token}/{suffix}"
        return resolve(src_root, rel, expected_cfg)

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
            items.append("-Wl,-force_load," + resolve(src_root, rel, expected_cfg))
            i += 1
            continue
        if arg.startswith("-L"):
            search_path = arg[2:]
            if search_path.startswith("bazel-out/"):
                resolved_search_path = resolve(src_root, search_path, expected_cfg)
                items.append("-L" + resolved_search_path)
                if solib_dir_token and solib_dir_token in search_path and gemma_lib_dir is None:
                    gemma_lib_dir = resolved_search_path
            else:
                items.append(arg)
            i += 1
            continue
        if arg.startswith("-l") and len(arg) > 2:
            lib_token = arg[2:]
            if lib_token.startswith("external/") and lib_token.endswith(".a"):
                if exec_root:
                    items.append(os.path.join(exec_root, lib_token))
                else:
                    items.append(resolve(src_root, lib_token, expected_cfg))
            else:
                items.append(arg)
            i += 1
            continue
        if re.fullmatch(r"(bazel-out/.+|external/.+)\.(a|lo|o)", arg):
            # Do not export Bazel's executable entrypoint object into downstream
            # CMake link interfaces; consumers provide their own main().
            if re.search(r"/_objs/litert_lm_main/litert_lm_main\.o$", arg):
                i += 1
                continue
            if arg.startswith("external/"):
                if exec_root:
                    items.append(os.path.join(exec_root, arg))
                else:
                    items.append(os.path.join(src_root, arg))
            else:
                items.append(resolve(src_root, arg, expected_cfg))
            i += 1
            continue
        if arg.startswith("-Wl,-exported_symbol,") or arg.startswith("-Wl,-exported_symbols_list,"):
            # Do not propagate Bazel's export restrictions from litert_lm_main into
            # EdgeKernel frameworks; those flags hide Gluecodium Swift symbols and
            # break downstream app linkage.
            i += 1
            continue
        if arg.startswith("-Wl,"):
            # Keep linker directives in link-item order so paired directives
            # like --start-lib/--end-lib wrap the intended archive group.
            items.append(arg)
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
  set(_litert_lm_aquery_runner "${CMAKE_CURRENT_BINARY_DIR}/LitertLmRunAquery_${PLATFORM}.cmake")
  file(WRITE "${_litert_lm_aquery_runner}" "execute_process(\n")
  file(APPEND "${_litert_lm_aquery_runner}"
       "  COMMAND ${_bazel_env} \"${_BAZEL_EXECUTABLE}\" aquery --output=jsonproto \"mnemonic(\\\"CppLink\\\", //runtime/engine:litert_lm_main)\" ${_litert_lm_aquery_extra_args}\n")
  file(APPEND "${_litert_lm_aquery_runner}"
       "  WORKING_DIRECTORY \"${_litert_lm_src_dir}\"\n")
  file(APPEND "${_litert_lm_aquery_runner}" "  RESULT_VARIABLE _litert_lm_aquery_rc\n")
  file(APPEND "${_litert_lm_aquery_runner}" "  OUTPUT_FILE \"${_litert_lm_aquery_json}\"\n")
  file(APPEND "${_litert_lm_aquery_runner}" "  ERROR_VARIABLE _litert_lm_aquery_err)\n")
  file(APPEND "${_litert_lm_aquery_runner}"
       "if(NOT _litert_lm_aquery_rc EQUAL 0)\n  message(FATAL_ERROR \"LiteRT-LM: bazel aquery failed:\\n${_litert_lm_aquery_err}\")\nendif()\n")
  add_custom_command(
    OUTPUT "${_litert_lm_link_frag}" "${_litert_lm_aquery_json}"
    COMMAND "${CMAKE_COMMAND}" -P "${_litert_lm_aquery_runner}"
    COMMAND "${_LITERT_LM_PYTHON3}" "${_litert_lm_extract_py}" "${_litert_lm_src_dir}"
            "${_litert_lm_aquery_json}" "${_litert_lm_link_frag}" "${_bazel_out_prefix}"
            "${_litert_lm_bazel_workspace}"
    DEPENDS "${_litert_lm_extract_py}" "${_litert_lm_aquery_runner}"
    WORKING_DIRECTORY "${_litert_lm_src_dir}"
    COMMENT "Extracting LiteRT-LM Bazel link interface (${PLATFORM})"
    VERBATIM)
  if(NOT TARGET litert_lm_link_interface)
    add_custom_target(litert_lm_link_interface DEPENDS "${_litert_lm_link_frag}")
  endif()
  # Refresh at configure time so generated projects (Xcode/Ninja) always snapshot
  # the filtered link surface, even when stale fragments already exist.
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
  file(WRITE "${_litert_lm_aquery_json}" "${_litert_lm_aquery_out}")
  execute_process(
    COMMAND "${_LITERT_LM_PYTHON3}" "${_litert_lm_extract_py}" "${_litert_lm_src_dir}"
            "${_litert_lm_aquery_json}" "${_litert_lm_link_frag}" "${_bazel_out_prefix}"
            "${_litert_lm_bazel_workspace}"
    RESULT_VARIABLE _litert_lm_extract_rc
    OUTPUT_VARIABLE _litert_lm_extract_out
    ERROR_VARIABLE _litert_lm_extract_err)
  if(NOT _litert_lm_extract_rc EQUAL 0)
    message(
      FATAL_ERROR
        "LiteRT-LM: failed to extract Bazel link line for litert_lm_main.\n${_litert_lm_extract_err}")
  endif()
  if(EDGEKERNEL_LITERTLM_DEBUG)
    message(STATUS "LiteRT-LM debug: aquery json => ${_litert_lm_aquery_json}")
    message(STATUS "LiteRT-LM debug: link fragment => ${_litert_lm_link_frag}")
  endif()
  include("${_litert_lm_link_frag}")

  if(EDGEKERNEL_LITERTLM_EXTRA_ARCHIVES)
    foreach(_extra_archive IN LISTS EDGEKERNEL_LITERTLM_EXTRA_ARCHIVES)
      if(NOT IS_ABSOLUTE "${_extra_archive}")
        message(FATAL_ERROR
                "EDGEKERNEL_LITERTLM_EXTRA_ARCHIVES entries must be absolute paths. Got: "
                "${_extra_archive}")
      endif()
      if(NOT EXISTS "${_extra_archive}")
        message(FATAL_ERROR
                "EDGEKERNEL_LITERTLM_EXTRA_ARCHIVES entry not found: ${_extra_archive}")
      endif()
      list(APPEND LITERT_LM_INTERFACE_LINK_ITEMS "${_extra_archive}")
    endforeach()
  endif()

  if(NOT PLATFORM STREQUAL "ANDROID")
    list(REMOVE_DUPLICATES LITERT_LM_INTERFACE_LINK_ITEMS)
    list(REMOVE_DUPLICATES LITERT_LM_INTERFACE_LINK_OPTIONS)
  endif()

  if(PLATFORM STREQUAL "ANDROID")
    set(_litert_lm_filtered_items)
    foreach(_litert_lm_item IN LISTS LITERT_LM_INTERFACE_LINK_ITEMS)
      if(_litert_lm_item MATCHES ".*/external/androidndk/.*/libc\\+\\+_static\\.a$")
        continue()
      endif()
      if(_litert_lm_item MATCHES ".*/external/androidndk/.*/libc\\+\\+abi\\.a$")
        continue()
      endif()
      # Bazel builds litert_lm with -z,max-page-size=4096 (4 KB). Strip it so our
      # consumer target (EdgeKernelAI) can apply -z,max-page-size=16384 via
      # target_link_options without being overridden by this propagated flag.
      if(_litert_lm_item STREQUAL "-Wl,-z,max-page-size=4096")
        continue()
      endif()
      list(APPEND _litert_lm_filtered_items "${_litert_lm_item}")
    endforeach()
    set(LITERT_LM_INTERFACE_LINK_ITEMS "${_litert_lm_filtered_items}")
  endif()

  if(NOT EDGEKERNEL_LITERTLM_PREBUILT)
    # Collect absolute .o/.a paths from the link surface as BYPRODUCTS so Ninja
    # knows the Bazel build command produces them and does not error with
    # "missing and no known rule to make it".
    set(_litert_lm_bazel_byproducts)
    foreach(_litert_lm_bp IN LISTS LITERT_LM_INTERFACE_LINK_ITEMS)
      if(_litert_lm_bp MATCHES "^/.+\\.(o|a)$")
        list(APPEND _litert_lm_bazel_byproducts "${_litert_lm_bp}")
      endif()
    endforeach()

    add_custom_command(
      OUTPUT "${_litert_lm_archive}" "${_litert_lm_build_config_h}"
      BYPRODUCTS ${_litert_lm_bazel_byproducts}
      COMMAND /bin/sh -c "if [ -e bazel-out ] && [ ! -L bazel-out ]; then rm -rf bazel-out; fi"
      COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" ${_bazel_args}
      DEPENDS "${_litert_lm_src_dir}/WORKSPACE" "${_litert_lm_src_dir}/.bazelrc"
      WORKING_DIRECTORY "${_litert_lm_src_dir}"
      COMMENT "Building LiteRT-LM via Bazel (${PLATFORM})"
      VERBATIM)

    if(NOT TARGET litert_lm_bazel_build)
      add_custom_target(litert_lm_bazel_build DEPENDS "${_litert_lm_archive}")
    endif()
  endif()

  list(LENGTH LITERT_LM_INTERFACE_LINK_ITEMS _litert_lm_link_item_count)
  message(STATUS "LiteRT-LM: ${PLATFORM} link surface has ${_litert_lm_link_item_count} "
                 "INTERFACE_LINK_ITEMS (from Bazel aquery)")

  set(_litert_lm_bazel_bin_include "${_litert_lm_src_dir}/${_bazel_out_prefix}")
  unset(EDGEKERNEL_BAZEL_EXEC_ROOT CACHE)
  if(IS_DIRECTORY "${_litert_lm_bazel_workspace}/external")
    set(EDGEKERNEL_BAZEL_EXEC_ROOT "${_litert_lm_bazel_workspace}" CACHE INTERNAL "Bazel execution_root")
  endif()

  # INTERFACE_INCLUDE_DIRECTORIES is validated at CMake generation time; during
  # parallel device+sim Bazel builds the execroot externals can be temporarily absent
  # → race condition → CMake error. Use INTERFACE_COMPILE_OPTIONS (-I flags) instead:
  # those are NOT path-validated by CMake.
  set(_litert_lm_interface_includes "${_litert_lm_src_dir}")
  # Use -isystem for Bazel-generated and external (third-party) include paths so that
  # compilers suppress warnings from headers in those directories (e.g. absl nullability
  # and gcc-compat extensions that fire under -Wpedantic -Werror).
  set(_litert_lm_generated_include_flags
      "-isystem${_litert_lm_bazel_bin_include}"
      "-isystem${_litert_lm_bazel_bin_include}/external/litert")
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
    # Paths are not validated here (INTERFACE_COMPILE_OPTIONS). Gradle configures
    # CMake before the first Bazel build; do not gate on IS_DIRECTORY.
    list(APPEND _litert_lm_generated_include_flags
         "-isystem${_litert_lm_bazel_workspace}/external/${_litert_lm_ext_tail}")
  endforeach()
  list(REMOVE_DUPLICATES _litert_lm_generated_include_flags)

  add_library(litert_lm STATIC IMPORTED GLOBAL)
  set_target_properties(
    litert_lm
    PROPERTIES IMPORTED_LOCATION "${_litert_lm_archive}"
               INTERFACE_INCLUDE_DIRECTORIES "${_litert_lm_interface_includes}"
               INTERFACE_COMPILE_OPTIONS "${_litert_lm_generated_include_flags}"
               INTERFACE_LINK_LIBRARIES "${LITERT_LM_INTERFACE_LINK_ITEMS}"
               INTERFACE_LINK_OPTIONS "${LITERT_LM_INTERFACE_LINK_OPTIONS}")
  set_property(TARGET litert_lm APPEND PROPERTY INTERFACE_SOURCES "${_litert_lm_build_config_h}")
  if(TARGET litert_lm_bazel_build)
    add_dependencies(litert_lm litert_lm_bazel_build)
  endif()
  add_dependencies(litert_lm litert_lm_link_interface)
endfunction()
