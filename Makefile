# Shortcuts from the repo root so you do not have to remember long cmake lines.
# `make lib` uses build/make-lib + Unix Makefiles (avoids clashing with an old Ninja configure in build/lib).
# Apple iOS targets need Xcode + JDK for Gluecodium (see README).

REQS := requirements.txt
TEST_BUILD := build/test
# Python deps go into .venv/ (PEP 668 safe on Homebrew/Linux). Interpreter used to create it: PYTHON=...
VENV_DIR := .venv
VENV_PY := $(CURDIR)/$(VENV_DIR)/bin/python
PYTHON ?= python3

.PHONY: help
help:
	@echo "CortexKernel — run from repo root"
	@echo ""
	@echo "  make lib              Root library: Greeter (CMake + Make)"
	@echo "  make test             test/ + CTest"
	@echo "  make standalone       platform/standalone CLI"
	@echo "  make all-build        all/ (combined IDE tree)"
	@echo "  make docs               Doxygen + m.css (venv in $(VENV_DIR)/)"
	@echo "  make ios              iOS xcframeworks (SwiftPM)"
	@echo "  make android          Android Greeter AAR (SDK, NDK, Gluecodium in Maven Local)"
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

.PHONY: lib
lib:
	cmake -S . -B build/make-lib -G "Unix Makefiles"
	cmake --build build/make-lib --target Greeter

.PHONY: test
test:
	cmake -S test -B $(TEST_BUILD)
	cmake --build $(TEST_BUILD)
	CTEST_OUTPUT_ON_FAILURE=1 cmake --build $(TEST_BUILD) --target test

.PHONY: standalone
standalone:
	cmake -S platform/standalone -B build/standalone
	cmake --build build/standalone

.PHONY: all-build
all-build:
	cmake -S all -B build
	cmake --build build

.PHONY: docs
docs: install-deps
	@if [ ! -x "$(VENV_PY)" ]; then echo "Missing $(VENV_PY); install-deps failed?"; exit 1; fi
	cmake -S documentation -B build/doc -DPython3_EXECUTABLE="$(VENV_PY)"
	cmake --build build/doc --target GenerateDocs

.PHONY: ios
ios:
	./scripts/build-ios-xcframeworks.sh

.PHONY: android
android:
	cd platform/android && ./gradlew :CortexKernelGreeter:assembleRelease
