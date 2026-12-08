# Shortcuts from the repo root so you do not have to remember long cmake lines.
# Apple iOS targets need Xcode + JDK for Gluecodium (see README).
SHELL := /bin/bash

REQS := requirements.txt
TEST_BUILD := build/test
STANDALONE_BUILD := build/standalone
IOS_BUILD := build/ios
# Logical CPU count: macOS sysctl, Linux nproc, POSIX getconf; fallback 8.
_EDGEKERNEL_NCPU := $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 8)
PARALLEL_JOBS ?= $(_EDGEKERNEL_NCPU)
CMAKE_BUILD_PARALLEL ?= --parallel $(PARALLEL_JOBS)
# iOS xcframework: incremental inner trees when OFF (default ON = rm sim/device before configure)
XCFRAMEWORK_CLEAN ?= ON
XCFRAMEWORK_VERBOSE ?= OFF
XCFRAMEWORK_LTO ?= OFF
XCFRAMEWORK_SERIALIZE_INNER_BUILDS ?= ON
XCFRAMEWORK_SIM_ARCHS ?= arm64
XCFRAMEWORK_DEVICE_ARCHS ?= arm64
# Optional: pin Xcode (CI), semver output dir under XCFrameworks/<ver>/
XCFRAMEWORK_VERSION ?=
XCODE_DEVELOPER_DIR ?=
ANDROID_DIR := platforms/android
SAMPLE_ANDROID_DIR := samples/android
ANDROID_GRADLE_TASK ?= publishToMavenLocal
# Model selection — used by `make test` and `make dev`.
# Override with MODEL_ID=<id>, m=<id> (short form), or use: make download-model <id>
MODEL_ID   ?= gemma-4-e2b
m          ?=
MODEL_REF  ?= main
MODELS_ROOT ?= third_party/models

# Resolve MODEL_FILES from MODEL_ID so DEV_MODEL_PATH is correct at make parse time.
_mf_gemma-4-e2b      := gemma-4-E2B-it.litertlm
_mf_gemma-4-e4b      := gemma-4-E4B-it.litertlm
_mf_gemma-3n-e2b     := gemma-3n-E2B-it.litertlm
_mf_gemma-3n-e4b     := gemma-3n-E4B-it.litertlm
_mf_gemma-3-1b       := Gemma3-1B-IT_multi-prefill-seq_q4_ekv4096.litertlm
_mf_gemma-3-270m     := gemma3-270m-it-q8.litertlm
_mf_functiongemma    := mobile-actions_q8_ekv1024.litertlm
_mf_phi-4-mini       := Phi-4-mini-instruct_multi-prefill-seq_q8_ekv4096.litertlm
_mf_qwen3-0.6b       := Qwen3-0.6B.litertlm
_mf_qwen2.5-1.5b     := Qwen2.5-1.5B-Instruct_multi-prefill-seq_q8_ekv4096.litertlm
_mf_deepseek-r1-1.5b := DeepSeek-R1-Distill-Qwen-1.5B_multi-prefill-seq_q8_ekv4096.litertlm
_mf_fastvlm-0.5b     := FastVLM-0.5B.litertlm
MODEL_FILES ?= $(_mf_$(MODEL_ID))

_ALL_MODEL_IDS := gemma-4-e2b gemma-4-e4b gemma-3n-e2b gemma-3n-e4b gemma-3-1b gemma-3-270m \
                 functiongemma phi-4-mini qwen3-0.6b qwen2.5-1.5b \
                 deepseek-r1-1.5b fastvlm-0.5b

# eval m=all or make eval all — run every model sequentially (download → eval → delete)
_EVAL_ALL :=
ifneq ($(filter all,$(MAKECMDGOALS)),)
  _EVAL_ALL := 1
endif
ifeq ($(m),all)
  _EVAL_ALL := 1
endif

# Effective model — m= short form overrides MODEL_ID; e.g. make test m=gemma-3-1b
_EFF_MODEL_ID   := $(or $(m),$(MODEL_ID))
_EFF_MODEL_FILES := $(_mf_$(_EFF_MODEL_ID))
_EFF_MODEL_PATH  := $(MODELS_ROOT)/$(_EFF_MODEL_ID)/$(_EFF_MODEL_FILES)

DEV_MODEL_PATH ?= $(MODELS_ROOT)/$(MODEL_ID)/$(MODEL_FILES)
LLAMA_MODEL_PATH ?= third_party/models/llama/model.gguf

# Default args for `make dev` (standalone CLI run; see platforms/standalone/src/main.cpp / cxxopts)
DEV_ARGS ?= --mode chat --model-path $(DEV_MODEL_PATH) --accelerator auto

# Gluecodium is not published to Maven Central; Gradle loads com.here.gluecodium:gluecodium
# from ~/.m2 after ./gradlew publishToMavenLocal in the CPM checkout (see README).
define GLUECODIUM_PUBLISH
	@set -e; \
	GC="$(1)/_deps/gluecodium-src"; \
	if [ ! -d "$$GC" ]; then \
	  echo "Expected Gluecodium at $$GC; run cmake for this build directory first."; exit 1; \
	fi; \
	echo "Publishing Gluecodium to Maven Local ($$GC)..."; \
	(cd "$$GC" && ./gradlew publishToMavenLocal)
endef
# Python deps go into .venv/ (PEP 668 safe on Homebrew/Linux). Interpreter used to create it: PYTHON=...
VENV_DIR := .venv
VENV_PY := $(CURDIR)/$(VENV_DIR)/bin/python
# Homebrew python3.14 venvs can lack a working pip (pyexpat); prefer 3.13 when installed.
PYTHON ?= $(shell command -v python3.13 >/dev/null 2>&1 && echo python3.13 || echo python3)

.PHONY: help
help:
	@echo "EdgeKernel — run from repo root"
	@echo "(Running \`make\` with no target prints this help; there is no implicit default build.)"
	@echo ""
	@echo "  make dev              build + run standalone CLI ($(DEV_ARGS))"
	@echo "  make dev <a|i>        Android sample or iOS sample (platform + install/logs; iOS uses device if available else Simulator)"
	@echo "  make platform         iOS xcframeworks + Android AARs (Maven Local)"
	@echo "  make platform <a|i>   Android publishToMavenLocal or iOS xcframeworks"
	@echo "  make format           clang-format + cmake-format: check then fix"
	@echo "  make format <c|f>     check-only or apply-fixes"
	@echo "  parallel build jobs:  PARALLEL_JOBS defaults to CPU count ($(_EDGEKERNEL_NCPU)); cmake build + inner iOS Xcode (override: make PARALLEL_JOBS=12 <target>)"
	@echo "  iOS xcframework opts: CLEAN=$(XCFRAMEWORK_CLEAN) VERBOSE=$(XCFRAMEWORK_VERBOSE) LTO=$(XCFRAMEWORK_LTO) SERIAL=$(XCFRAMEWORK_SERIALIZE_INNER_BUILDS) SIM_ARCHS=$(XCFRAMEWORK_SIM_ARCHS) DEV_ARCHS=$(XCFRAMEWORK_DEVICE_ARCHS) VERSION=$(XCFRAMEWORK_VERSION) DEVELOPER_DIR=<path>"
	@echo "  make lint             the CI gate: clang-format and clang-tidy (pinned tools, see requirements.txt)"
	@echo "  make tidy             run clang-tidy via CMake static analyzer integration"
	@echo "  make test             test/ + CTest (default model: $(MODEL_ID); override: make test m=gemma-3-1b)"
	@echo "  make docs               Doxygen + m.css (venv in $(VENV_DIR)/)"
	@echo "  make clean            full cleanup (rm -rf build/, xcframeworks, cmake-build-*, Gradle clean)"
	@echo "  make clean <a|i|s>    scoped: Android Gradle / iOS artifacts / standalone build dir only"
	@echo "  make set-version VERSION=x.y.z   bump semver in CMake, Gradle, iOS sample (three-part, e.g. 1.2.0)"
	@echo "  make install-deps       create $(VENV_DIR)/ if needed; pip install -r requirements.txt"
	@echo "  make setup-deps [ai [litertlm]] download dependency groups (scalable scoped setup)"
	@echo "  make download-model <model-id>   download model into third_party/models/<model-id>/"
	@echo "  make download-model              list all available model IDs"
	@echo "  make download-dataset    download EdgeMMEval benchmark dataset via scripts/download_edgemmeval.py"
	@echo "  make eval               run EdgeMMEval on AUTO backend — GPU on macOS/Android, CPU elsewhere (default model: $(MODEL_ID))"
	@echo "  make eval <cpu|gpu|npu> run EdgeMMEval on a specific backend; override model: make eval m=gemma-3-1b"
	@echo "  make eval all           run EdgeMMEval across all models: download → eval → delete (keeps gemma-4-e2b)"
	@echo "  make eval m=all         same as above (alternate syntax)"
	@echo ""

# One install for all packages in requirements.txt (format tools + doc libs) into .venv/.
.PHONY: install-deps install-format-tools install-docs-deps install-dev-deps
install-deps install-format-tools install-docs-deps install-dev-deps:
	@if [ ! -x "$(VENV_PY)" ]; then \
	  echo "Creating $(VENV_DIR) with $(PYTHON)..."; \
	  $(PYTHON) -m venv "$(VENV_DIR)"; \
	fi
	@if ! "$(VENV_PY)" -m pip --version >/dev/null 2>&1; then \
	  echo "No working pip in $(VENV_DIR) (common with python3.14 venv on Homebrew)."; \
	  echo "Fix: rm -rf $(VENV_DIR) && make install-deps PYTHON=python3.13"; \
	  exit 1; \
	fi
	"$(VENV_PY)" -m pip install -U pip
	"$(VENV_PY)" -m pip install -r $(REQS)

.PHONY: check-format fix-format
check-format:
	@set -e; \
	if [ -x "$(VENV_PY)" ]; then export PATH="$(CURDIR)/$(VENV_DIR)/bin:$$PATH"; fi; \
	cmake -S test -B $(TEST_BUILD); \
	cmake --build $(TEST_BUILD) $(CMAKE_BUILD_PARALLEL) --target check-format

fix-format:
	@set -e; \
	if [ -x "$(VENV_PY)" ]; then export PATH="$(CURDIR)/$(VENV_DIR)/bin:$$PATH"; fi; \
	cmake -S test -B $(TEST_BUILD); \
	cmake --build $(TEST_BUILD) $(CMAKE_BUILD_PARALLEL) --target fix-format

.PHONY: lint
# Same gate as CI. Pinned tools: pip install clang-format==14.0.6 clang-tidy==23.1.4
lint:
	cmake -S test -B build/lint -DEDGEKERNEL_WITH_LITERTLM=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	cmake --build build/lint $(CMAKE_BUILD_PARALLEL)
	scripts/lint.sh build/lint

.PHONY: tidy
tidy:
	@command -v clang-tidy >/dev/null 2>&1 || { \
	  echo "clang-tidy not found in PATH."; \
	  echo "Install it, then retry 'make tidy'."; \
	  echo "macOS (Homebrew): brew install llvm"; \
	  echo "If needed, add LLVM bin to PATH (example):"; \
	  echo '  export PATH="/opt/homebrew/opt/llvm/bin:$$PATH"'; \
	  exit 1; \
	}
	cmake -S test -B $(TEST_BUILD) -DUSE_STATIC_ANALYZER=clang-tidy
	cmake --build $(TEST_BUILD) $(CMAKE_BUILD_PARALLEL)

.PHONY: format c f
# Short goals c / f: use with `make format c` or `make format f`
c:
	@if [ "$(MAKECMDGOALS)" = "c" ]; then \
	  printf '%s\n' "Use: make format c (check) or make format f (fix)" >&2; exit 1; fi

f:
	@if [ "$(MAKECMDGOALS)" = "f" ]; then \
	  printf '%s\n' "Use: make format c (check) or make format f (fix)" >&2; exit 1; fi

format:
	@if [ -n "$(filter c,$(MAKECMDGOALS))" ] && [ -n "$(filter f,$(MAKECMDGOALS))" ]; then \
	  printf '%s\n' "Specify only one of c or f" >&2; exit 1; fi
	@if [ -n "$(filter c,$(MAKECMDGOALS))" ]; then $(MAKE) check-format; \
	elif [ -n "$(filter f,$(MAKECMDGOALS))" ]; then $(MAKE) fix-format; \
	else $(MAKE) check-format && $(MAKE) fix-format; fi

.PHONY: gluecodium-maven-local-test gluecodium-maven-local-standalone
gluecodium-maven-local-test:
	$(call GLUECODIUM_PUBLISH,$(TEST_BUILD))
gluecodium-maven-local-standalone:
	$(call GLUECODIUM_PUBLISH,$(STANDALONE_BUILD))
.PHONY: test check-model
ENABLE_SANITIZERS ?= ON

check-model:
	@if [ -f "$(abspath $(_EFF_MODEL_PATH))" ]; then \
	  echo "Model found: $(abspath $(_EFF_MODEL_PATH))"; \
	else \
	  echo "Model not found at: $(abspath $(_EFF_MODEL_PATH))"; \
	  echo "Run: make download-model $(_EFF_MODEL_ID)"; \
	  echo "Integration tests will be skipped."; \
	fi

# `make test`: CTest prints failed-test output on stdout (fd 2 is only brief summaries). Tee merged
# 2>&1 so build/log/test/*_err.log matches the full transcript, not just CTest's stderr.
test: check-model
	cmake -S test -B $(TEST_BUILD) -DEDGEKERNEL_WITH_LITERTLM=ON -DENABLE_SANITIZERS=$(ENABLE_SANITIZERS)
	$(MAKE) gluecodium-maven-local-test
	cmake --build $(TEST_BUILD) $(CMAKE_BUILD_PARALLEL)
	@mkdir -p build/log/test; \
	_ts=$$(date +%Y%m%d_%H%M%S); \
	_log="build/log/test/$${_ts}_$(_EFF_MODEL_ID).log"; \
	_err="build/log/test/$${_ts}_$(_EFF_MODEL_ID)_err.log"; \
	_rc_file=$$(mktemp); \
	printf '=== CTest  model=%s  started=%s ===\n' "$(_EFF_MODEL_ID)" "$$(date)" | tee "$$_log" "$$_err"; \
	{ CTEST_OUTPUT_ON_FAILURE=1 LITERT_MODEL_PATH=$(abspath $(_EFF_MODEL_PATH)) \
	    LITERT_MODEL_ID=$(_EFF_MODEL_ID) LLAMA_MODEL_PATH=$(abspath $(LLAMA_MODEL_PATH)) \
	    ctest --test-dir $(TEST_BUILD) -LE edgemmeval; \
	  echo $$? > "$$_rc_file"; \
	} 2>&1 | tee -a "$$_log" "$$_err"; \
	_rc=$$(cat "$$_rc_file"); rm -f "$$_rc_file"; \
	printf '=== finished=%s  exit=%s ===\n' "$$(date)" "$$_rc" | tee -a "$$_log" "$$_err"; \
	echo "==> Test stdout log: $$_log"; \
	echo "==> Test stderr log: $$_err (same full transcript; CTest reports failures on stdout)"; \
	exit $$_rc

.PHONY: test-tsan
# TSan and UBSan are mutually exclusive; ENABLE_SANITIZERS=OFF disables the UBSan block.
# LITERT_MODEL_PATH is intentionally omitted: the prebuilt LiteRT-LM library is not
# TSan-instrumented and its internal optionals throw bad_optional_access under TSan.
# SKIP_IF_NO_MODEL() guards skip all model-dependent tests automatically.
test-tsan:
	cmake -S test -B build/test-tsan -DEDGEKERNEL_WITH_LITERTLM=ON -DENABLE_SANITIZERS=OFF \
		-DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer -g" \
		-DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
	$(MAKE) gluecodium-maven-local-test TEST_BUILD=build/test-tsan
	cmake --build build/test-tsan $(CMAKE_BUILD_PARALLEL)
	CTEST_OUTPUT_ON_FAILURE=1 cmake --build build/test-tsan $(CMAKE_BUILD_PARALLEL) --target test

.PHONY: test-android-compile
# Compile-only cross-build to detect Android NDK issues early.
# Requires ANDROID_NDK_HOME to point to a valid NDK installation, e.g.:
#   export ANDROID_NDK_HOME=$$ANDROID_HOME/ndk/28.1.13356709
test-android-compile:
	@test -n "$(ANDROID_NDK_HOME)" || { \
	  echo "ERROR: ANDROID_NDK_HOME is not set."; \
	  echo "Set it to your NDK installation directory, e.g.:"; \
	  echo "  export ANDROID_NDK_HOME=\$$ANDROID_HOME/ndk/28.1.13356709"; \
	  exit 1; \
	}
	@test -f "$(ANDROID_NDK_HOME)/build/cmake/android.toolchain.cmake" || { \
	  echo "ERROR: Android toolchain not found at $(ANDROID_NDK_HOME)/build/cmake/android.toolchain.cmake"; \
	  echo "Check that ANDROID_NDK_HOME points to a valid NDK (r25+)."; \
	  exit 1; \
	}
	cmake -S test -B build/test-android \
		-DCMAKE_TOOLCHAIN_FILE=$(ANDROID_NDK_HOME)/build/cmake/android.toolchain.cmake \
		-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
		-DEDGEKERNEL_WITH_LITERTLM=ON -DENABLE_SANITIZERS=OFF \
		-DEDGEKERNEL_LITERTLM_PLATFORM=ANDROID \
		"-DCMAKE_CXX_FLAGS=-Wno-unused-parameter -Wno-sign-compare"
	$(MAKE) gluecodium-maven-local-test TEST_BUILD=build/test-android
	cmake --build build/test-android $(CMAKE_BUILD_PARALLEL)

.PHONY: test-ios-device-compile test-ios-sim-compile test-ios-compile
# Compile-only cross-builds to detect iOS SDK issues early.
# Requires macOS + Xcode (no separate toolchain file: CMake 3.14+ has native iOS support).
# CMAKE_CROSSCOMPILING=TRUE suppresses doctest_discover_tests so no binary execution on host.
test-ios-sim-compile:
	@uname -s | grep -q Darwin || { echo "ERROR: iOS cross-compile requires macOS."; exit 1; }
	@xcode-select -p >/dev/null 2>&1 || { echo "ERROR: Xcode not found. Install Xcode and run 'sudo xcode-select --switch /Applications/Xcode.app'."; exit 1; }
	cmake -S test -B build/test-ios-sim \
		-DCMAKE_SYSTEM_NAME=iOS \
		-DCMAKE_OSX_SYSROOT=iphonesimulator \
		-DCMAKE_OSX_ARCHITECTURES=arm64 \
		-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
		-DEDGEKERNEL_WITH_LITERTLM=ON -DENABLE_SANITIZERS=OFF \
		-DEDGEKERNEL_LITERTLM_PLATFORM=IOS_SIM
	$(MAKE) gluecodium-maven-local-test TEST_BUILD=build/test-ios-sim
	cmake --build build/test-ios-sim $(CMAKE_BUILD_PARALLEL)

test-ios-device-compile:
	@uname -s | grep -q Darwin || { echo "ERROR: iOS cross-compile requires macOS."; exit 1; }
	@xcode-select -p >/dev/null 2>&1 || { echo "ERROR: Xcode not found. Install Xcode and run 'sudo xcode-select --switch /Applications/Xcode.app'."; exit 1; }
	cmake -S test -B build/test-ios-device \
		-DCMAKE_SYSTEM_NAME=iOS \
		-DCMAKE_OSX_SYSROOT=iphoneos \
		-DCMAKE_OSX_ARCHITECTURES=arm64 \
		-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
		-DEDGEKERNEL_WITH_LITERTLM=ON -DENABLE_SANITIZERS=OFF \
		-DEDGEKERNEL_LITERTLM_PLATFORM=IOS_DEVICE
	$(MAKE) gluecodium-maven-local-test TEST_BUILD=build/test-ios-device
	cmake --build build/test-ios-device $(CMAKE_BUILD_PARALLEL)

test-ios-compile: test-ios-sim-compile test-ios-device-compile

.PHONY: dev a i litert litertlm _dev-cli
# Short goals a / i: use with `make dev a` or `make dev i` (or `make platform a` / `make platform i`)
a:
	@if [ "$(MAKECMDGOALS)" = "a" ]; then \
	  printf '%s\n' "Use: make dev a or make platform a" >&2; exit 1; fi

i:
	@if [ "$(MAKECMDGOALS)" = "i" ]; then \
	  printf '%s\n' "Use: make dev i or make platform i" >&2; exit 1; fi

s:
	@if [ "$(MAKECMDGOALS)" = "s" ]; then \
	  printf '%s\n' "Use: make clean s (remove $(STANDALONE_BUILD))" >&2; exit 1; fi

full:
	@if [ "$(MAKECMDGOALS)" = "full" ]; then \
	  printf '%s\n' "Use: make clean (full cleanup)" >&2; exit 1; fi

dev:
	@_a="$(filter a,$(MAKECMDGOALS))"; _i="$(filter i,$(MAKECMDGOALS))"; \
	if [ -n "$$_a" ] && [ -n "$$_i" ]; then printf '%s\n' "Specify only one of a or i" >&2; exit 1; fi; \
	if [ -n "$$_a" ]; then $(MAKE) setup-deps ai litertlm && $(MAKE) _warn-model-missing && $(MAKE) platform a && MODEL_ID=$(_EFF_MODEL_ID) MODEL_FILES=$(_EFF_MODEL_FILES) bash "$(CURDIR)/scripts/run-sample-android.sh"; \
	elif [ -n "$$_i" ]; then $(MAKE) setup-deps ai litertlm && $(MAKE) _warn-model-missing && $(MAKE) platform i && MODEL_ID=$(_EFF_MODEL_ID) MODEL_FILES=$(_EFF_MODEL_FILES) bash "$(CURDIR)/scripts/run-sample-ios.sh"; \
	else $(MAKE) _dev-cli; fi

_dev-cli:
	$(MAKE) setup-deps ai litertlm
	$(MAKE) _warn-model-missing
	cmake -S platforms/standalone -B $(STANDALONE_BUILD) -DEDGEKERNEL_WITH_LITERTLM=ON
	$(MAKE) gluecodium-maven-local-standalone
	cmake --build $(STANDALONE_BUILD) $(CMAKE_BUILD_PARALLEL)
	"$(STANDALONE_BUILD)/EdgeKernel" $(DEV_ARGS)

.PHONY: platform _platform-android _platform-ios
platform:
	@_a="$(filter a,$(MAKECMDGOALS))"; _i="$(filter i,$(MAKECMDGOALS))"; \
	if [ -n "$$_a" ] && [ -n "$$_i" ]; then printf '%s\n' "Specify only one of a or i" >&2; exit 1; fi; \
	if [ -n "$$_a" ]; then $(MAKE) _platform-android; \
	elif [ -n "$$_i" ]; then $(MAKE) _platform-ios; \
	else $(MAKE) _platform-ios && $(MAKE) _platform-android; fi

_platform-android:
	$(MAKE) setup-deps ai litertlm
	cd $(ANDROID_DIR) && ./gradlew $(ANDROID_GRADLE_TASK)

# A Gradle daemon started by the binding generator keeps make waiting until its 3 h idle timeout.
_platform-ios: export GRADLE_OPTS += -Dorg.gradle.daemon=false
_platform-ios:
	$(MAKE) setup-deps ai litertlm
	cmake -S platforms/ios -B $(IOS_BUILD) -DEDGEKERNEL_XCFRAMEWORK_JOBS=$(PARALLEL_JOBS) \
		-DEDGEKERNEL_XCFRAMEWORK_CLEAN=$(XCFRAMEWORK_CLEAN) \
		-DEDGEKERNEL_XCFRAMEWORK_VERBOSE=$(XCFRAMEWORK_VERBOSE) \
		-DEDGEKERNEL_XCFRAMEWORK_LTO=$(XCFRAMEWORK_LTO) \
		-DEDGEKERNEL_XCFRAMEWORK_SERIALIZE_INNER_BUILDS=$(XCFRAMEWORK_SERIALIZE_INNER_BUILDS) \
		-DEDGEKERNEL_XCFRAMEWORK_SIM_ARCHS=$(XCFRAMEWORK_SIM_ARCHS) \
		-DEDGEKERNEL_XCFRAMEWORK_DEVICE_ARCHS=$(XCFRAMEWORK_DEVICE_ARCHS) \
		$(if $(strip $(XCFRAMEWORK_VERSION)),-DEDGEKERNEL_XCFRAMEWORK_VERSION=$(XCFRAMEWORK_VERSION)) \
		$(if $(strip $(XCODE_DEVELOPER_DIR)),-DEDGEKERNEL_XCODE_DEVELOPER_DIR=$(XCODE_DEVELOPER_DIR))
	cmake --build $(IOS_BUILD) $(CMAKE_BUILD_PARALLEL) --target build_xcframeworks
	scripts/bundle-ios-gemma.sh --frameworks platforms/ios/XCFrameworks \
		--prebuilt third_party/litert_lm/LiteRT-LM-0.11.0/prebuilt

.PHONY: setup-deps ai download-model download-dataset _warn-model-missing \
        gemma-4-e2b gemma-4-e4b gemma-3n-e2b gemma-3n-e4b gemma-3-1b gemma-3-270m \
        functiongemma phi-4-mini qwen3-0.6b qwen2.5-1.5b \
        deepseek-r1-1.5b fastvlm-0.5b

# Model ID positional args for `make download-model <id>` — guard against standalone use.
gemma-4-e2b gemma-4-e4b gemma-3n-e2b gemma-3n-e4b gemma-3-1b gemma-3-270m \
functiongemma phi-4-mini qwen3-0.6b qwen2.5-1.5b \
deepseek-r1-1.5b fastvlm-0.5b:
	@if [ "$(MAKECMDGOALS)" = "$@" ]; then \
	  printf '%s\n' "Use: make download-model $@" >&2; exit 1; fi

ai:
	@if [ "$(MAKECMDGOALS)" = "ai" ]; then \
	  printf '%s\n' "Use: make setup-deps ai [litertlm]" >&2; exit 1; fi

litert:
	@if [ "$(MAKECMDGOALS)" = "litert" ]; then \
	  printf '%s\n' "Use: make setup-deps ai litertlm (or: ai litert)" >&2; exit 1; fi

litertlm:
	@if [ "$(MAKECMDGOALS)" = "litertlm" ]; then \
	  printf '%s\n' "Use: make setup-deps ai litertlm (or: ai litert)" >&2; exit 1; fi

setup-deps:
	@scope="$(filter-out setup-deps,$(MAKECMDGOALS))"; \
	bash scripts/setup-deps.sh $$scope

download-model:
	@_id="$(firstword $(filter $(_ALL_MODEL_IDS),$(MAKECMDGOALS)))"; \
	if [ -z "$$_id" ]; then \
	  echo "Available models (usage: make download-model <id>):"; \
	  echo "  gemma-4-e2b      Gemma 4 E2B IT     text+vision+audio  ~2.6 GB"; \
	  echo "  gemma-4-e4b      Gemma 4 E4B IT     text+vision+audio  ~3.7 GB"; \
	  echo "  gemma-3n-e2b     Gemma 3n E2B IT    text+vision+audio  ~2.5 GB"; \
	  echo "  gemma-3n-e4b     Gemma 3n E4B IT    text+vision+audio  ~4.0 GB"; \
	  echo "  gemma-3-1b       Gemma 3 1B IT                         ~850 MB"; \
	  echo "  gemma-3-270m     Gemma 3 270M IT                       ~215 MB"; \
	  echo "  phi-4-mini       Phi-4-mini Instruct                   ~3.8 GB"; \
	  echo "  qwen3-0.6b       Qwen3 0.6B                            ~430 MB"; \
	  echo "  qwen2.5-1.5b     Qwen2.5 1.5B Instruct                 ~1.1 GB"; \
	  echo "  deepseek-r1-1.5b DeepSeek R1 Distill 1.5B              ~1.1 GB"; \
	  echo "  fastvlm-0.5b     FastVLM 0.5B       vision              ~320 MB"; \
	else \
	  MODEL_ID="$$_id" MODEL_REF="$(MODEL_REF)" MODELS_ROOT="$(MODELS_ROOT)" bash scripts/download-model.sh; \
	fi

download-dataset:
	@"$(VENV_PY)" scripts/download_edgemmeval.py

_warn-model-missing:
	@set -e; \
	missing=0; \
	for model_file in $(_EFF_MODEL_FILES); do \
	  model_path="$(MODELS_ROOT)/$(_EFF_MODEL_ID)/$$model_file"; \
	  if [ ! -f "$$model_path" ]; then \
	    missing=1; \
	    break; \
	  fi; \
	done; \
	if [ "$$missing" -eq 1 ]; then \
	  echo "WARNING: model files not found under $(MODELS_ROOT)/$(_EFF_MODEL_ID)."; \
	  echo "Build will continue, but model-backed runtime flows may fail until models are downloaded."; \
	  echo "Run: make download-model"; \
	fi

# ── EdgeMMEval quality benchmark ─────────────────────────────────────────────
EDGEMMEVAL_DIR := samples/shared/datasets/edgemmeval

.PHONY: check-edgemmeval
check-edgemmeval:
	@if [ -f "$(EDGEMMEVAL_DIR)/metadata.jsonl" ]; then \
	  echo "EdgeMMEval dataset found: $(EDGEMMEVAL_DIR)"; \
	else \
	  echo "EdgeMMEval dataset not found at $(EDGEMMEVAL_DIR)/metadata.jsonl"; \
	  echo "Tests will skip gracefully — dataset is optional."; \
	fi

# Detect backend argument from MAKECMDGOALS: make eval [gpu|cpu|npu]
# gpu/cpu/npu/auto are declared as no-op phony targets so Make doesn't error.
# Default: AUTO (platform picks best: GPU on macOS/Android, CPU elsewhere).
# Override with cpu / gpu / npu.
_EVAL_ACCEL := AUTO
ifneq ($(filter cpu,$(MAKECMDGOALS)),)
  _EVAL_ACCEL := CPU
else ifneq ($(filter gpu,$(MAKECMDGOALS)),)
  _EVAL_ACCEL := GPU
else ifneq ($(filter npu,$(MAKECMDGOALS)),)
  _EVAL_ACCEL := NPU
endif

# macOS Metal GPU: enable if on Darwin and the prebuilt accelerator dylib exists.
_LITERT_PREBUILT_DIR := $(abspath third_party/litert_lm/LiteRT-LM-0.11.0/prebuilt/macos_arm64)
ifeq ($(shell uname),Darwin)
  _EVAL_METAL_GPU_FLAG := -DEDGEKERNEL_LITERTLM_MACOS_METAL_GPU=ON
  _EVAL_DYLD_PREFIX    := DYLD_LIBRARY_PATH="$(_LITERT_PREBUILT_DIR):$$DYLD_LIBRARY_PATH"
else
  _EVAL_METAL_GPU_FLAG :=
  _EVAL_DYLD_PREFIX    :=
endif

.PHONY: gpu cpu npu auto all
gpu cpu npu auto all: ;

.PHONY: eval
ifeq ($(_EVAL_ALL),1)
eval: check-edgemmeval
else
eval: check-model check-edgemmeval
endif
	cmake -S test -B build/test-edgemmeval \
		-DEDGEKERNEL_WITH_LITERTLM=ON \
		$(_EVAL_METAL_GPU_FLAG) \
		-DENABLE_SANITIZERS=$(ENABLE_SANITIZERS)
	$(MAKE) gluecodium-maven-local-test TEST_BUILD=build/test-edgemmeval
	cmake --build build/test-edgemmeval $(CMAKE_BUILD_PARALLEL)
	@mkdir -p build/log/eval; \
	_ts=$$(date +%Y%m%d_%H%M%S); \
	if [ "$(_EVAL_ALL)" = "1" ]; then \
	  _summary="build/log/eval/$${_ts}_ALL_$(_EVAL_ACCEL).log"; \
	  _status=$$(mktemp); \
	  printf '=== EdgeMMEval ALL  accel=%s  started=%s ===\n' \
	      "$(_EVAL_ACCEL)" "$$(date)" | tee "$$_summary"; \
	  _failed=0; \
	  for _mid in $(_ALL_MODEL_IDS); do \
	    echo "" | tee -a "$$_summary"; \
	    printf -- '--- [%s] %s ---\n' "$$(date +%H:%M:%S)" "$$_mid" | tee -a "$$_summary"; \
	    if ! MODEL_ID="$$_mid" MODEL_REF="$(MODEL_REF)" MODELS_ROOT="$(MODELS_ROOT)" \
	        bash scripts/download-model.sh 2>&1 | tee -a "$$_summary"; then \
	      printf '  %-26s  SKIP  (download failed)\n' "$$_mid" | tee -a "$$_status"; \
	      continue; \
	    fi; \
	    _litertlm=$$(ls "$(CURDIR)/$(MODELS_ROOT)/$$_mid/"*.litertlm 2>/dev/null | head -1); \
	    if [ -z "$$_litertlm" ]; then \
	      printf '  %-26s  SKIP  (no .litertlm after download)\n' "$$_mid" | tee -a "$$_status"; \
	      continue; \
	    fi; \
	    _mlog="build/log/eval/$${_ts}_$${_mid}_$(_EVAL_ACCEL).log"; \
	    _merr="build/log/eval/$${_ts}_$${_mid}_$(_EVAL_ACCEL)_err.log"; \
	    printf '=== EdgeMMEval  model=%s  accel=%s  started=%s ===\n' \
	        "$$_mid" "$(_EVAL_ACCEL)" "$$(date)" | tee "$$_mlog"; \
	    _mfailed=0; \
	    for mod in text image audio multiturn structured_output tool_call combination; do \
	      _rc="$$_mlog.$${mod}.rc"; \
	      { $(_EVAL_DYLD_PREFIX) LITERT_MODEL_PATH="$$_litertlm" \
	          TF_CPP_MIN_LOG_LEVEL=3 \
	          build/test-edgemmeval/EdgeKernelEdgeMMEvalTests \
	          --test-case="*$${mod}*$(_EVAL_ACCEL)*"; \
	        echo $$? > "$$_rc"; \
	      } 1> >(tee -a "$$_mlog") 2>>"$$_merr"; wait; \
	      [ "$$(cat $$_rc 2>/dev/null)" = "0" ] || _mfailed=1; \
	      rm -f "$$_rc"; \
	    done; \
	    printf '=== finished=%s  exit=%s ===\n' "$$(date)" "$$_mfailed" | tee -a "$$_mlog"; \
	    echo "==> Model log: $$_mlog (stderr: $$_merr)" | tee -a "$$_summary"; \
	    if [ $$_mfailed -eq 0 ]; then \
	      printf '  %-26s  PASS\n' "$$_mid" | tee -a "$$_status"; \
	    else \
	      printf '  %-26s  FAIL\n' "$$_mid" | tee -a "$$_status"; \
	      _failed=1; \
	    fi; \
	    if [ "$$_mid" != "gemma-4-e2b" ]; then \
	      echo "==> Removing $(MODELS_ROOT)/$$_mid"; \
	      rm -rf "$(MODELS_ROOT)/$$_mid"; \
	    else \
	      echo "==> Keeping $$_mid (default model)"; \
	    fi; \
	  done; \
	  echo ""; \
	  printf '=== EVAL-ALL FINAL STATUS  accel=%s  finished=%s ===\n' \
	      "$(_EVAL_ACCEL)" "$$(date)" | tee -a "$$_summary"; \
	  cat "$$_status" | tee -a "$$_summary"; \
	  printf '=== overall: %s ===\n' "$$([ $$_failed -eq 0 ] && echo PASS || echo FAIL)" \
	      | tee -a "$$_summary"; \
	  rm -f "$$_status"; \
	  echo "==> Summary log: $$_summary"; \
	  exit $$_failed; \
	else \
	  _log="build/log/eval/$${_ts}_$(_EFF_MODEL_ID)_$(_EVAL_ACCEL).log"; \
	  _err="build/log/eval/$${_ts}_$(_EFF_MODEL_ID)_$(_EVAL_ACCEL)_err.log"; \
	  printf '=== EdgeMMEval  model=%s  accel=%s  started=%s ===\n' \
	      "$(_EFF_MODEL_ID)" "$(_EVAL_ACCEL)" "$$(date)" | tee "$$_log"; \
	  _failed=0; \
	  for mod in text image audio multiturn structured_output tool_call combination; do \
	    _rc_file="$$_log.$${mod}.rc"; \
	    { $(_EVAL_DYLD_PREFIX) LITERT_MODEL_PATH=$(abspath $(_EFF_MODEL_PATH)) \
	        TF_CPP_MIN_LOG_LEVEL=3 \
	        build/test-edgemmeval/EdgeKernelEdgeMMEvalTests \
	        --test-case="*$${mod}*$(_EVAL_ACCEL)*"; \
	      echo $$? > "$$_rc_file"; \
	    } 1> >(tee -a "$$_log") 2>>"$$_err"; wait; \
	    [ "$$(cat $$_rc_file 2>/dev/null)" = "0" ] || _failed=1; \
	    rm -f "$$_rc_file"; \
	  done; \
	  printf '=== finished=%s  exit=%s ===\n' "$$(date)" "$$_failed" | tee -a "$$_log"; \
	  echo "==> Eval stdout log: $$_log"; \
	  echo "==> Eval stderr log: $$_err"; \
	  exit $$_failed; \
	fi

# Backwards-compatible alias
.PHONY: test-edgemmeval
test-edgemmeval: eval

.PHONY: docs
docs: install-deps
	@if [ ! -x "$(VENV_PY)" ]; then echo "Missing $(VENV_PY); install-deps failed?"; exit 1; fi
	cmake -S docs -B build/doc -DPython3_EXECUTABLE="$(VENV_PY)"
	cmake --build build/doc $(CMAKE_BUILD_PARALLEL) --target GenerateDocs

.PHONY: set-version
set-version:
	@test -n "$(VERSION)" || (echo "Usage: make set-version VERSION=1.2.3"; exit 1)
	python3 "$(CURDIR)/scripts/set-version.py" "$(VERSION)"

.PHONY: ios android
ios:
	@$(MAKE) platform i

android:
	@$(MAKE) platform a

.PHONY: clean _clean-android _clean-ios _clean-standalone _clean-full
clean:
	@_a="$(filter a,$(MAKECMDGOALS))"; _i="$(filter i,$(MAKECMDGOALS))"; \
	_s="$(filter s,$(MAKECMDGOALS))"; \
	_n=0; [ -n "$$_a" ] && _n=$$((_n+1)); [ -n "$$_i" ] && _n=$$((_n+1)); \
	[ -n "$$_s" ] && _n=$$((_n+1)); \
	if [ $$_n -gt 1 ]; then \
	  printf '%s\n' "Specify only one of a, i, s after clean (plain \`make clean\` is full cleanup)." >&2; exit 1; \
	fi; \
	if [ $$_n -eq 1 ]; then \
	  if [ -n "$$_a" ]; then $(MAKE) _clean-android; \
	  elif [ -n "$$_i" ]; then $(MAKE) _clean-ios; \
	  else $(MAKE) _clean-standalone; fi; \
	else \
	  $(MAKE) _clean-full; \
	fi

_clean-android:
	@find "$(CURDIR)/third_party/litert_lm" -mindepth 1 -maxdepth 1 -type d -name 'LiteRT-LM-*' \
	  -exec sh -c 'rm -rf "$$1"/bazel-out "$$1"/bazel-bin "$$1"/bazel-testlogs; rm -f "$$1"/bazel-LiteRT-LM-*' _ {} \; 2>/dev/null || true
	@find "$(CURDIR)/$(ANDROID_DIR)" -mindepth 2 -maxdepth 2 -type d -name '.cxx' -exec rm -rf {} + 2>/dev/null || true
	cd $(ANDROID_DIR) && ./gradlew clean
	cd $(SAMPLE_ANDROID_DIR) && ./gradlew clean

_clean-ios:
	rm -rf "$(CURDIR)/$(IOS_BUILD)" "$(CURDIR)/build/xcframework"
	@find "$(CURDIR)/platforms/ios/XCFrameworks" -name '*.xcframework' -exec rm -rf {} + 2>/dev/null || true

_clean-standalone:
	rm -rf "$(CURDIR)/$(STANDALONE_BUILD)"

_clean-full:
	rm -rf "$(CURDIR)/build"
	@cd "$(CURDIR)" && find . -maxdepth 1 -type d -name 'cmake-build-*' -exec rm -rf {} +
	@find "$(CURDIR)/platforms/ios/XCFrameworks" -name '*.xcframework' -exec rm -rf {} + 2>/dev/null || true
	$(MAKE) _clean-android
