# Shortcuts from the repo root so you do not have to remember long cmake lines.
# `make lib` uses build/make-lib + Unix Makefiles (avoids clashing with an old Ninja configure in build/lib).
# Apple iOS targets need Xcode + JDK for Gluecodium (see README).

REQS := requirements.txt
TEST_BUILD := build/test
LIB_BUILD := build/make-lib
STANDALONE_BUILD := build/standalone
ALL_BUILD := build
IOS_BUILD := build/ios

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
	@echo "  make lib              Root library: Greeter (CMake + Make)"
	@echo "  make test             test/ + CTest (runs Gluecodium publishToMavenLocal when needed)"
	@echo "  make standalone       platform/standalone CLI"
	@echo "  make all              all/ (combined IDE tree)"
	@echo "  make docs               Doxygen + m.css (venv in $(VENV_DIR)/)"
	@echo "  make ios              iOS xcframeworks (SwiftPM)"
	@echo "  make android          Android AARs: Greeter + CortexKernel + ConnectorsLiteRT"
	@echo "  make set-version VERSION=x.y.z   bump semver in CMake, Gradle, iOS sample (three-part, e.g. 1.2.0)"
	@echo "  make install-deps       create $(VENV_DIR)/ if needed; pip install -r requirements.txt"
	@echo "  make check-format       clang-format + cmake-format check (no writes)"
	@echo "  make fix-format         apply clang-format + cmake-format"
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

.PHONY: check-format
check-format:
	@set -e; \
	if [ -x "$(VENV_PY)" ]; then export PATH="$(CURDIR)/$(VENV_DIR)/bin:$$PATH"; fi; \
	cmake -S test -B $(TEST_BUILD); \
	cmake --build $(TEST_BUILD) --target check-format

.PHONY: fix-format
fix-format:
	@set -e; \
	if [ -x "$(VENV_PY)" ]; then export PATH="$(CURDIR)/$(VENV_DIR)/bin:$$PATH"; fi; \
	cmake -S test -B $(TEST_BUILD); \
	cmake --build $(TEST_BUILD) --target fix-format

.PHONY: gluecodium-maven-local-test gluecodium-maven-local-lib gluecodium-maven-local-standalone gluecodium-maven-local-all
gluecodium-maven-local-test:
	$(call GLUECODIUM_PUBLISH,$(TEST_BUILD))
gluecodium-maven-local-lib:
	$(call GLUECODIUM_PUBLISH,$(LIB_BUILD))
gluecodium-maven-local-standalone:
	$(call GLUECODIUM_PUBLISH,$(STANDALONE_BUILD))
gluecodium-maven-local-all:
	$(call GLUECODIUM_PUBLISH,$(ALL_BUILD))

.PHONY: lib
lib:
	cmake -S . -B $(LIB_BUILD) -G "Unix Makefiles"
	$(MAKE) gluecodium-maven-local-lib
	cmake --build $(LIB_BUILD) --target Greeter

.PHONY: test
test:
	cmake -S test -B $(TEST_BUILD)
	$(MAKE) gluecodium-maven-local-test
	cmake --build $(TEST_BUILD)
	CTEST_OUTPUT_ON_FAILURE=1 cmake --build $(TEST_BUILD) --target test

.PHONY: standalone
standalone:
	cmake -S platform/standalone -B $(STANDALONE_BUILD)
	$(MAKE) gluecodium-maven-local-standalone
	cmake --build $(STANDALONE_BUILD)

.PHONY: all
all:
	cmake -S all -B $(ALL_BUILD)
	$(MAKE) gluecodium-maven-local-all
	cmake --build $(ALL_BUILD)

.PHONY: docs
docs: install-deps
	@if [ ! -x "$(VENV_PY)" ]; then echo "Missing $(VENV_PY); install-deps failed?"; exit 1; fi
	cmake -S documentation -B build/doc -DPython3_EXECUTABLE="$(VENV_PY)"
	cmake --build build/doc --target GenerateDocs

.PHONY: set-version
set-version:
	@test -n "$(VERSION)" || (echo "Usage: make set-version VERSION=1.2.3"; exit 1)
	python3 "$(CURDIR)/scripts/set-version.py" "$(VERSION)"

.PHONY: ios
ios:
	cmake -S platform/ios -B $(IOS_BUILD)
	cmake --build $(IOS_BUILD) --target build_xcframeworks

.PHONY: android
android:
	cd platform/android && ./gradlew :CortexKernelGreeter:assembleRelease :CortexKernel:assembleRelease :CortexKernelConnectorsLiteRT:assembleRelease
