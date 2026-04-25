# Shortcuts from the repo root so you do not have to remember long cmake lines.
# Apple iOS targets need Xcode + JDK for Gluecodium (see README).

REQS := requirements.txt
TEST_BUILD := build/test
STANDALONE_BUILD := build/standalone
ALL_BUILD := build
IOS_BUILD := build/ios
PARALLEL_JOBS ?= 4
CMAKE_BUILD_PARALLEL ?= --parallel $(PARALLEL_JOBS)
ANDROID_DIR := platforms/android
SAMPLE_ANDROID_DIR := samples/android
ANDROID_GRADLE_TASK ?= assembleRelease
CLEAN_PATHS := build platforms/ios/XCFrameworks/*.xcframework
MODEL_REPO ?= litert-community/gemma-4-E2B-it-litert-lm
MODEL_FILES ?= gemma-4-E2B-it.litertlm
MODEL_REF ?= main
MODELS_ROOT ?= third_party/models
MODEL_DIR_NAME ?= $(subst /,__,$(MODEL_REPO))

# Default args for `make dev` (standalone CLI run)
DEV_ARGS ?= --name World --lang en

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
PYTHON ?= python3

.PHONY: help
help:
	@echo "CortexKernel — run from repo root"
	@echo "(Running \`make\` with no target prints this help; there is no implicit default build.)"
	@echo ""
	@echo "  make dev              build + run standalone CLI ($(DEV_ARGS))"
	@echo "  make dev a            Android sample (make platform a, then install + logs)"
	@echo "  make dev i            iOS sample (make platform i, then build + Simulator + logs)"
	@echo "  make platform         iOS xcframeworks + Android AARs"
	@echo "  make platform a       Android AARs only"
	@echo "  make platform i       iOS xcframeworks only"
	@echo "  make format           clang-format + cmake-format: check then fix"
	@echo "  make format c         check only (no writes)"
	@echo "  make format f         apply fixes"
	@echo "  parallel build jobs:  PARALLEL_JOBS=$(PARALLEL_JOBS) (override: make PARALLEL_JOBS=12 <target>)"
	@echo "  make tidy             run clang-tidy via CMake static analyzer integration"
	@echo "  make test             test/ + CTest (runs Gluecodium publishToMavenLocal when needed)"
	@echo "  make all              all/ (combined IDE tree)"
	@echo "  make docs               Doxygen + m.css (venv in $(VENV_DIR)/)"
	@echo "  make clean            remove generated outputs (CMake/iOS/Android + samples)"
	@echo "  make set-version VERSION=x.y.z   bump semver in CMake, Gradle, iOS sample (three-part, e.g. 1.2.0)"
	@echo "  make install-deps       create $(VENV_DIR)/ if needed; pip install -r requirements.txt"
	@echo "  make setup-deps [ai [litert]] download dependency groups (scalable scoped setup)"
	@echo "  make download-model      download Hugging Face model files into third_party/models/<model-dir>"
	@echo ""

# One install for all packages in requirements.txt (format tools + doc libs) into .venv/.
.PHONY: install-deps install-format-tools install-docs-deps install-dev-deps
install-deps install-format-tools install-docs-deps install-dev-deps:
	@if [ ! -x "$(VENV_PY)" ]; then \
	  echo "Creating $(VENV_DIR) with $(PYTHON)..."; \
	  $(PYTHON) -m venv "$(VENV_DIR)"; \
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

.PHONY: gluecodium-maven-local-test gluecodium-maven-local-standalone gluecodium-maven-local-all
gluecodium-maven-local-test:
	$(call GLUECODIUM_PUBLISH,$(TEST_BUILD))
gluecodium-maven-local-standalone:
	$(call GLUECODIUM_PUBLISH,$(STANDALONE_BUILD))
gluecodium-maven-local-all:
	$(call GLUECODIUM_PUBLISH,$(ALL_BUILD))

.PHONY: test
test:
	cmake -S test -B $(TEST_BUILD)
	$(MAKE) gluecodium-maven-local-test
	cmake --build $(TEST_BUILD) $(CMAKE_BUILD_PARALLEL)
	CTEST_OUTPUT_ON_FAILURE=1 cmake --build $(TEST_BUILD) $(CMAKE_BUILD_PARALLEL) --target test

.PHONY: dev a i litert _dev-cli
# Short goals a / i: use with `make dev a` or `make dev i` (or `make platform a` / `make platform i`)
a:
	@if [ "$(MAKECMDGOALS)" = "a" ]; then \
	  printf '%s\n' "Use: make dev a or make platform a" >&2; exit 1; fi

i:
	@if [ "$(MAKECMDGOALS)" = "i" ]; then \
	  printf '%s\n' "Use: make dev i or make platform i" >&2; exit 1; fi

dev:
	@_a="$(filter a,$(MAKECMDGOALS))"; _i="$(filter i,$(MAKECMDGOALS))"; \
	if [ -n "$$_a" ] && [ -n "$$_i" ]; then printf '%s\n' "Specify only one of a or i" >&2; exit 1; fi; \
	if [ -n "$$_a" ]; then $(MAKE) setup-deps ai litert && $(MAKE) download-model && $(MAKE) setup-litert-android ANDROID_ABI=android_arm64 && $(MAKE) platform a && bash "$(CURDIR)/scripts/run-sample-android.sh"; \
	elif [ -n "$$_i" ]; then $(MAKE) setup-deps ai litert && $(MAKE) download-model && $(MAKE) setup-litert-macos && $(MAKE) platform i && bash "$(CURDIR)/scripts/run-sample-ios.sh"; \
	else $(MAKE) _dev-cli; fi

_dev-cli:
	$(MAKE) setup-deps ai litert
	$(MAKE) download-model
	$(MAKE) setup-litert-macos
	cmake -S platforms/standalone -B $(STANDALONE_BUILD) -DCK_WITH_LITERT=ON
	$(MAKE) gluecodium-maven-local-standalone
	cmake --build $(STANDALONE_BUILD) $(CMAKE_BUILD_PARALLEL)
	"$(STANDALONE_BUILD)/CortexKernel" $(DEV_ARGS)

.PHONY: platform _platform-android _platform-ios
platform:
	@_a="$(filter a,$(MAKECMDGOALS))"; _i="$(filter i,$(MAKECMDGOALS))"; \
	if [ -n "$$_a" ] && [ -n "$$_i" ]; then printf '%s\n' "Specify only one of a or i" >&2; exit 1; fi; \
	if [ -n "$$_a" ]; then $(MAKE) _platform-android; \
	elif [ -n "$$_i" ]; then $(MAKE) _platform-ios; \
	else $(MAKE) _platform-ios && $(MAKE) _platform-android; fi

_platform-android:
	$(MAKE) setup-deps ai litert
	$(MAKE) setup-litert-android ANDROID_ABI=android_arm64
	cd $(ANDROID_DIR) && ./gradlew $(ANDROID_GRADLE_TASK)

_platform-ios:
	$(MAKE) setup-deps ai litert
	$(MAKE) setup-litert-macos
	cmake -S platforms/ios -B $(IOS_BUILD)
	cmake --build $(IOS_BUILD) $(CMAKE_BUILD_PARALLEL) --target build_xcframeworks

.PHONY: setup-deps ai download-model setup-litert-model setup-litert-macos setup-litert-android
ai:
	@if [ "$(MAKECMDGOALS)" = "ai" ]; then \
	  printf '%s\n' "Use: make setup-deps ai [litert]" >&2; exit 1; fi

litert:
	@if [ "$(MAKECMDGOALS)" = "litert" ]; then \
	  printf '%s\n' "Use: make setup-deps ai litert" >&2; exit 1; fi

setup-deps:
	@scope="$(filter-out setup-deps,$(MAKECMDGOALS))"; \
	bash scripts/setup-deps.sh $$scope

download-model:
	@MODEL_REPO="$(MODEL_REPO)" MODEL_FILES="$(MODEL_FILES)" MODEL_REF="$(MODEL_REF)" MODELS_ROOT="$(MODELS_ROOT)" MODEL_DIR_NAME="$(MODEL_DIR_NAME)" bash scripts/download-model.sh

setup-litert-model:
	@echo "WARNING: setup-litert-model is deprecated. Use download-model."
	@$(MAKE) download-model

setup-litert-macos:
	@cp third_party/litert/macos_arm64/libLiteRt.dylib third_party/litert/litert_cc_sdk/litert_cc_sdk/libLiteRt.dylib
	@cp third_party/litert/macos_arm64/libLiteRt.dylib third_party/litert/litert_cc_sdk/litert_cc_sdk/libLiteRt.so

setup-litert-android:
	@cp third_party/litert/$(ANDROID_ABI)/libLiteRt.so third_party/litert/litert_cc_sdk/litert_cc_sdk/libLiteRt.so

.PHONY: all
all:
	cmake -S all -B $(ALL_BUILD)
	$(MAKE) gluecodium-maven-local-all
	cmake --build $(ALL_BUILD) $(CMAKE_BUILD_PARALLEL)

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

.PHONY: clean
clean:
	rm -rf $(CLEAN_PATHS)
	@cd "$(CURDIR)" && find . -maxdepth 1 -type d -name 'cmake-build-*' -exec rm -rf {} +
	cd $(ANDROID_DIR) && ./gradlew clean
	cd $(SAMPLE_ANDROID_DIR) && ./gradlew clean
