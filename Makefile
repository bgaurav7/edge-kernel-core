# Shortcuts from the repo root so you do not have to remember long cmake lines.
# `make lib` uses build/make-lib + Unix Makefiles (avoids clashing with an old Ninja configure in build/lib).
# Apple iOS targets need Xcode + JDK for Gluecodium (see README).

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
	@echo ""

.PHONY: lib
lib:
	cmake -S . -B build/make-lib -G "Unix Makefiles"
	cmake --build build/make-lib --target Greeter

.PHONY: test
test:
	cmake -S test -B build/test
	cmake --build build/test
	CTEST_OUTPUT_ON_FAILURE=1 cmake --build build/test --target test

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
