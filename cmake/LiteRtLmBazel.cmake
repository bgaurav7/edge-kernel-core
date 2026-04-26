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

  set(_bazel_target "//runtime/engine:litert_lm_lib")
  set(_bazel_args build)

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

  list(APPEND _bazel_args "${_bazel_target}")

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
  # INTERFACE_INCLUDE_DIRECTORIES on IMPORTED targets must exist at generate time; generated LiteRT
  # headers are not there until Bazel has run at least once in this workspace.
  if(NOT EXISTS "${_litert_lm_build_config_h}")
    message(STATUS "LiteRT-LM: Bazel build at configure time (generated headers not present yet)")
    execute_process(
      COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" ${_bazel_args}
      WORKING_DIRECTORY "${_litert_lm_src_dir}"
      RESULT_VARIABLE _litert_lm_cfg_bazel_rc
      ERROR_VARIABLE _litert_lm_cfg_bazel_err
      OUTPUT_VARIABLE _litert_lm_cfg_bazel_out)
    if(NOT _litert_lm_cfg_bazel_rc EQUAL 0)
      message(FATAL_ERROR "LiteRT-LM: configure-time Bazel build failed:\n${_litert_lm_cfg_bazel_err}")
    endif()
    if(NOT EXISTS "${_litert_lm_build_config_h}")
      message(
        FATAL_ERROR
          "LiteRT-LM: expected generated header after Bazel build:\n  ${_litert_lm_build_config_h}")
    endif()
  endif()

  # Risk 2: Move Bazel build from configure-time execute_process to build-time custom command/target.
  set(_litert_lm_archive
      "${_litert_lm_src_dir}/${_bazel_out_prefix}/runtime/engine/liblitert_lm_lib.a")
  if(NOT EXISTS "${_litert_lm_archive}")
    add_custom_command(
      OUTPUT "${_litert_lm_archive}"
      COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" ${_bazel_args}
      WORKING_DIRECTORY "${_litert_lm_src_dir}"
      COMMENT "Building LiteRT-LM via Bazel (${PLATFORM})"
      VERBATIM)
  else()
    message(STATUS "LiteRT-LM: using cached Bazel archive for ${PLATFORM}: ${_litert_lm_archive}")
  endif()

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

  # Single source of truth for macOS: CppLink argv from `bazel aquery --output=jsonproto`.
  if(PLATFORM STREQUAL "MACOS")
    set(_litert_lm_extract_py "${CMAKE_CURRENT_BINARY_DIR}/LitertLmExtractLink.py")
    file(WRITE "${_litert_lm_extract_py}" [=====[
import json
import os
import re
import subprocess
import sys


def resolve(src: str, p: str) -> str:
    if not p.startswith("bazel-out/"):
        return p
    full = os.path.join(src, p)
    if os.path.exists(full):
        return full
    m = re.match(r"bazel-out/([^/]+)/bin/(.+)$", p)
    if m:
        cfg, rest = m.groups()
        if "-exec-" not in cfg:
            import glob

            cand = glob.glob(os.path.join(src, "bazel-out", f"{cfg}-exec-*", "bin", rest))
            if cand:
                return sorted(cand)[0]
    return full


def main() -> None:
    bazel = os.environ.get("LITERT_LM_BAZEL", "bazelisk")
    src = sys.argv[1]
    out = sys.argv[2]
    extra = sys.argv[3:]
    cmd = [
        bazel,
        "aquery",
        "--output=jsonproto",
        'mnemonic("CppLink", //runtime/engine:litert_lm_main)',
    ] + extra
    r = subprocess.run(cmd, cwd=src, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr or "")
        raise SystemExit(r.returncode)
    argv = json.loads(r.stdout)["actions"][0]["arguments"]
    _bazel_cfg = "darwin_arm64-opt"
    for _scan in argv:
        if isinstance(_scan, str) and _scan.startswith("-Lbazel-out/"):
            _m = re.match(r"-Lbazel-out/([^/]+)/bin/", _scan)
            if _m:
                _bazel_cfg = _m.group(1)
                break
        if isinstance(_scan, str) and _scan.startswith("bazel-out/") and "/bin/" in _scan:
            _m = re.match(r"bazel-out/([^/]+)/bin/", _scan)
            if _m:
                _bazel_cfg = _m.group(1)
                break

    def solib_rpath(src_root: str, loader_token: str) -> str:
        if "_solib_darwin_arm64/" in loader_token:
            _suffix = loader_token.split("_solib_darwin_arm64/", 1)[1]
            _rel = f"bazel-out/{_bazel_cfg}/bin/_solib_darwin_arm64/{_suffix}"
            return resolve(src_root, _rel)
        return ""

    items = []
    opts = []
    gemma_lib_dir = None
    n = len(argv)
    i = 0
    tail = False
    while i < n:
        a = argv[i]
        if a.endswith("cc_wrapper.sh"):
            i += 1
            continue
        if a == "-lc++":
            opts.append(a)
            i += 1
            continue
        if a.startswith("-Wl,-oso_prefix"):
            i += 1
            continue
        if a == "-o":
            i += 2
            continue
        if a.endswith("litert_lm_main.o"):
            i += 1
            continue
        if (not tail) and a == "-headerpad_max_install_names":
            tail = True
        if tail:
            if a == "-Wl,-rpath,@loader_path" and gemma_lib_dir:
                opts.append("-Wl,-rpath," + gemma_lib_dir)
                i += 1
                continue
            if a == "-framework" and i + 1 < n:
                opts.append("-Wl,-framework," + argv[i + 1])
                i += 2
                continue
            if a == "-target" and i + 1 < n:
                opts.extend([a, argv[i + 1]])
                i += 2
                continue
            opts.append(a)
            i += 1
            continue
        if a.startswith("-Wl,-force_load,"):
            path = a[len("-Wl,-force_load,") :]
            items.append("-Wl,-force_load," + resolve(src, path))
            i += 1
            continue
        if re.fullmatch(r"bazel-out/.+\.a", a):
            items.append(resolve(src, a))
            i += 1
            continue
        if a == "-Xlinker" and i + 1 < n:
            if (
                argv[i + 1] == "-rpath"
                and i + 3 < n
                and argv[i + 2] == "-Xlinker"
                and argv[i + 3].startswith("@loader_path")
            ):
                _sr = solib_rpath(src, argv[i + 3])
                if _sr:
                    items.append("-Wl,-rpath," + _sr)
                    if gemma_lib_dir is None:
                        gemma_lib_dir = _sr
                i += 4
                continue
            items.extend(["-Xlinker", argv[i + 1]])
            i += 2
            continue
        if a.startswith("-L"):
            lp = a[2:]
            if lp.startswith("bazel-out/"):
                rlp = resolve(src, lp)
                items.append("-L" + rlp)
                if "_solib_darwin_arm64" in lp:
                    gemma_lib_dir = rlp
            else:
                items.append(a)
            i += 1
            continue
        if a.startswith("-l") and len(a) > 2:
            items.append(a)
            i += 1
            continue
        i += 1

    _opts = []
    _skip = False
    for _o in opts:
        if _skip:
            _skip = False
            continue
        if _o == "-target":
            _skip = True
            continue
        _opts.append(_o)
    opts = _opts

    def esc_cmake(s: str) -> str:
        return s.replace("\\", "\\\\").replace('"', '\\"')

    with open(out, "w", encoding="utf-8") as f:
        f.write("set(LITERT_LM_INTERFACE_LINK_ITEMS\n")
        for it in items:
            f.write(f'  "{esc_cmake(it)}"\n')
        f.write(")\n")
        f.write("set(LITERT_LM_INTERFACE_LINK_OPTIONS\n")
        for o in opts:
            f.write(f'  "{esc_cmake(o)}"\n')
        f.write(")\n")


if __name__ == "__main__":
    main()
]=====])
    execute_process(
      COMMAND
        "${CMAKE_COMMAND}" -E env "LITERT_LM_BAZEL=${_BAZEL_EXECUTABLE}"
        "${_LITERT_LM_PYTHON3}" "${_litert_lm_extract_py}" "${_litert_lm_src_dir}"
        "${_litert_lm_link_frag}" ${_litert_lm_aquery_extra_args}
      RESULT_VARIABLE _litert_lm_extract_rc
      OUTPUT_VARIABLE _litert_lm_extract_out
      ERROR_VARIABLE _litert_lm_extract_err)
    if(NOT _litert_lm_extract_rc EQUAL 0)
      message(
        FATAL_ERROR
          "LiteRT-LM: failed to extract Bazel link line for litert_lm_main.\n${_litert_lm_extract_err}")
    endif()
    include("${_litert_lm_link_frag}")
  else()
    # Non-macOS: harvest archives from cquery (unordered); keep parity with Bazel objects.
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
    set(_litert_lm_relative_archives)
    set(_litert_lm_archive_basenames_seen)
    foreach(_dep_file IN LISTS _dep_file_list)
      if(_dep_file MATCHES "\\.(a|lo)$")
        if(_dep_file MATCHES "^bazel-out/" OR _dep_file MATCHES "^external/")
          list(APPEND _litert_lm_relative_archives "${_dep_file}")
          set(_litert_lm_dep_archive "${_litert_lm_src_dir}/${_dep_file}")
          if(NOT EXISTS "${_litert_lm_dep_archive}")
            if(_dep_file MATCHES "^bazel-out/([^/]+)/bin/(.+)$")
              set(_bazel_cfg "${CMAKE_MATCH_1}")
              set(_bazel_rest "${CMAKE_MATCH_2}")
              if(NOT _bazel_cfg MATCHES "-exec-")
                file(GLOB _litert_lm_dep_archive_glob
                     "${_litert_lm_src_dir}/bazel-out/${_bazel_cfg}-exec-*/bin/${_bazel_rest}")
                if(_litert_lm_dep_archive_glob)
                  list(SORT _litert_lm_dep_archive_glob)
                  list(GET _litert_lm_dep_archive_glob 0 _litert_lm_dep_archive)
                endif()
              endif()
            endif()
          endif()
          if(EXISTS "${_litert_lm_dep_archive}")
            if(_dep_file MATCHES "\\.a$")
              get_filename_component(_litert_lm_dep_basename "${_litert_lm_dep_archive}" NAME)
              list(FIND _litert_lm_archive_basenames_seen "${_litert_lm_dep_basename}" _dup_index)
              if(_dup_index EQUAL -1)
                list(APPEND _litert_lm_archive_basenames_seen "${_litert_lm_dep_basename}")
                list(APPEND _litert_lm_transitive_archives "${_litert_lm_dep_archive}")
              endif()
            elseif(_dep_file MATCHES "\\.lo$" AND APPLE)
              list(APPEND _litert_lm_transitive_archives
                   "-Wl,-force_load,${_litert_lm_dep_archive}")
            elseif(_dep_file MATCHES "\\.lo$")
              list(APPEND _litert_lm_transitive_archives "${_litert_lm_dep_archive}")
            endif()
          endif()
        endif()
      endif()
    endforeach()

    set(_required_relative_archives
        "runtime/engine/liblitert_lm_lib.a"
        "runtime/engine/libengine_settings.a"
        "runtime/engine/libio_types.a"
        "runtime/conversation/libconversation.a"
        "runtime/conversation/libio_types.a")
    set(_missing_required_archives)
    foreach(_required_rel IN LISTS _required_relative_archives)
      set(_required_found FALSE)
      foreach(_dep_rel IN LISTS _litert_lm_relative_archives)
        if(_dep_rel MATCHES "${_required_rel}$")
          set(_required_found TRUE)
          break()
        endif()
      endforeach()
      if(NOT _required_found)
        list(APPEND _missing_required_archives "${_required_rel}")
      endif()
    endforeach()
    if(_missing_required_archives)
      string(JOIN ", " _missing_required_archives_str ${_missing_required_archives})
      message(FATAL_ERROR
              "LiteRT-LM transitive archive harvest missing expected archives: "
              "${_missing_required_archives_str}")
    endif()

    list(REMOVE_ITEM _litert_lm_transitive_archives "${_litert_lm_archive}")
    list(REMOVE_DUPLICATES _litert_lm_transitive_archives)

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
        list(APPEND _litert_lm_transitive_archives "${_extra_archive}")
      endforeach()
    endif()

    list(REMOVE_DUPLICATES _litert_lm_transitive_archives)
    set(LITERT_LM_INTERFACE_LINK_ITEMS "${_litert_lm_transitive_archives}")
    set(LITERT_LM_INTERFACE_LINK_OPTIONS)
    if(APPLE)
      list(APPEND LITERT_LM_INTERFACE_LINK_OPTIONS "-framework" "CoreFoundation")
    endif()
  endif()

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

  list(LENGTH LITERT_LM_INTERFACE_LINK_ITEMS _litert_lm_link_item_count)
  message(STATUS "LiteRT-LM: ${PLATFORM} link surface has ${_litert_lm_link_item_count} "
                 "INTERFACE_LINK_ITEMS (from Bazel aquery or cquery)")

  # Risk 2/3: Imported target links against harvested archives and depends on build target.
  # @litert generated headers (e.g. litert/build_common/build_config.h) live under bazel-out/.../bin/external/litert
  # after litert_lm_bazel_build, not only under execroot/external/litert sources.
  set(_litert_lm_litert_gen_include "${_litert_lm_src_dir}/${_bazel_out_prefix}/external/litert")
  # LiteRT-LM protos (e.g. runtime/proto/engine.pb.h) are generated under bazel-out/.../bin/runtime/...
  set(_litert_lm_bazel_bin_include "${_litert_lm_src_dir}/${_bazel_out_prefix}")
  # Includes for LiteRT-LM runtime headers: use bazel-<workspace> -> execroot symlink (not output-base hash paths).
  # Order: full @litert tree first (tflite/, litert/, …), then other // from @ externals from runtime/*.h.
  set(_litert_lm_candidate_includes
      "${_litert_lm_src_dir}/runtime/engine"
      "${_litert_lm_src_dir}"
      "${_litert_lm_litert_gen_include}"
      "${_litert_lm_bazel_bin_include}"
      "${_litert_lm_bazel_workspace}/external/litert"
      "${_litert_lm_bazel_workspace}/external/com_google_absl"
      "${_litert_lm_bazel_workspace}/external/com_google_protobuf/src"
      "${_litert_lm_bazel_workspace}/external/com_googlesource_code_re2"
      "${_litert_lm_bazel_workspace}/external/minizip"
      "${_litert_lm_bazel_workspace}/external/nlohmann_json/include"
      "${_litert_lm_bazel_workspace}/external/sentencepiece"
      "${_litert_lm_bazel_workspace}/external/tokenizers_cpp"
      "${_litert_lm_bazel_workspace}/external/zlib"
      "${_litert_lm_bazel_workspace}/external/org_tensorflow")
  set(_litert_lm_interface_includes)
  foreach(_inc IN LISTS _litert_lm_candidate_includes)
    # Generated headers (e.g. litert/build_common/build_config.h) and bazel-bin protos appear only
    # after litert_lm_bazel_build. Configure often runs first, so IS_DIRECTORY would omit them and
    # the build graph would never pick up -I .../bazel-out/.../bin/external/litert.
    if(_inc STREQUAL "${_litert_lm_litert_gen_include}"
       OR _inc STREQUAL "${_litert_lm_bazel_bin_include}")
      list(APPEND _litert_lm_interface_includes "${_inc}")
    elseif(IS_DIRECTORY "${_inc}")
      list(APPEND _litert_lm_interface_includes "${_inc}")
    endif()
  endforeach()

  # The bazel-<workspace> symlink is often created only after the first Bazel build. CMake configure
  # can run earlier, so IS_DIRECTORY checks above skip external/ trees and compilation loses Abseil
  # headers (#include "absl/..."). execution_root always points at the live external/ checkout.
  execute_process(
    COMMAND ${_bazel_env} "${_BAZEL_EXECUTABLE}" info execution_root
    WORKING_DIRECTORY "${_litert_lm_src_dir}"
    RESULT_VARIABLE _litert_lm_exec_root_rc
    OUTPUT_VARIABLE _litert_lm_exec_root
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(_litert_lm_exec_root_rc EQUAL 0 AND IS_DIRECTORY "${_litert_lm_exec_root}/external")
    foreach(_ext_tail IN ITEMS com_google_absl
                               com_google_protobuf/src
                               com_googlesource_code_re2
                               minizip
                               nlohmann_json/include
                               sentencepiece
                               tokenizers_cpp
                               zlib
                               org_tensorflow
                               litert)
      set(_litert_lm_ext_inc "${_litert_lm_exec_root}/external/${_ext_tail}")
      if(IS_DIRECTORY "${_litert_lm_ext_inc}")
        list(APPEND _litert_lm_interface_includes "${_litert_lm_ext_inc}")
      endif()
    endforeach()
  endif()
  list(REMOVE_DUPLICATES _litert_lm_interface_includes)

  add_library(litert_lm STATIC IMPORTED GLOBAL)
  set_target_properties(
    litert_lm
    PROPERTIES IMPORTED_LOCATION "${_litert_lm_archive}"
               INTERFACE_INCLUDE_DIRECTORIES "${_litert_lm_interface_includes}"
               INTERFACE_LINK_LIBRARIES "${LITERT_LM_INTERFACE_LINK_ITEMS}"
               INTERFACE_LINK_OPTIONS "${LITERT_LM_INTERFACE_LINK_OPTIONS}")
  add_dependencies(litert_lm litert_lm_bazel_build)
endfunction()
