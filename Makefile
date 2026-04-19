# Shortcuts from the repo root so you do not have to remember long cmake lines.
# `make lib` uses build/make-lib + Unix Makefiles (avoids clashing with an old Ninja configure in build/lib).
# Apple iOS targets need Xcode + JDK for Gluecodium (see README).

FORMAT_REQS := requirements.txt
TEST_BUILD := build/test

.PHONY: help
help:
	@echo "CortexKernel — run from repo root"
	@echo ""
	@echo "  make lib              Root library: Greeter (CMake + Make)"
	@echo "  make test             test/ + CTest"
	@echo "  make standalone       platform/standalone CLI"
	@echo "  make all-build        all/ (combined IDE tree)"
	@echo "  make docs             Doxygen + m.css (install: pip install -r documentation/requirements.txt)"
	@echo "  make ios              iOS xcframeworks (SwiftPM)"
	@echo "  make android          Android Greeter AAR (SDK, NDK, Gluecodium in Maven Local)"
	@echo "  make install-format-tools   pipx install packages from requirements.txt (format/lint)"
	@echo "  make check-format       clang-format + cmake-format check (no writes)"
	@echo "  make fix-format         apply clang-format + cmake-format"
	@echo ""

.PHONY: install-format-tools
install-format-tools:
	@command -v pipx >/dev/null 2>&1 || { \
	  echo "pipx not found. Install: python3 -m pip install --user pipx && pipx ensurepath"; \
	  exit 1; \
	}
	@while IFS= read -r line || [ -n "$$line" ]; do \
	  line=$${line%%#*}; \
	  line=$$(echo "$$line" | sed 's/^[[:space:]]*//;s/[[:space:]]*$$//'); \
	  [ -z "$$line" ] && continue; \
	  pipx install "$$line"; \
	done < $(FORMAT_REQS)

.PHONY: check-format
check-format:
	cmake -S test -B $(TEST_BUILD)
	cmake --build $(TEST_BUILD) --target check-format

.PHONY: fix-format
fix-format:
	cmake -S test -B $(TEST_BUILD)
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
docs:
	cmake -S documentation -B build/doc
	cmake --build build/doc --target GenerateDocs

.PHONY: ios
ios:
	./scripts/build-ios-xcframeworks.sh

.PHONY: android
android:
	cd platform/android && ./gradlew :CortexKernelGreeter:assembleRelease
