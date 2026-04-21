if(ANDROID)
  add_library(Greeter SHARED GreeterImpl.cpp)
  # Keep JNI name libcortexkernel.so / System.loadLibrary("CortexKernel")
  set_target_properties(Greeter PROPERTIES OUTPUT_NAME CortexKernel)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  # Shared library + Swift generator produce a framework (Gluecodium calculator pattern).
  add_library(Greeter SHARED GreeterImpl.cpp)
else()
  add_library(Greeter STATIC GreeterImpl.cpp)
endif()

# Match the CPM tag; Gradle resolves `com.here.gluecodium:gluecodium` from
# mavenLocal after running `./gradlew publishToMavenLocal` in
# `${gluecodium_SOURCE_DIR}` (documented in README).
set_target_properties(Greeter PROPERTIES GLUECODIUM_VERSION "14.1.1" CXX_STANDARD 17)

gluecodium_generate(Greeter GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(Greeter PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../../lime/Greeter.lime")

if(ANDROID)
  set_target_properties(
    Greeter
    PROPERTIES GLUECODIUM_JAVA_NONNULL_ANNOTATION "androidx.annotation.NonNull"
               GLUECODIUM_JAVA_NULLABLE_ANNOTATION "androidx.annotation.Nullable"
               GLUECODIUM_JAVA_PACKAGE "com.cortexswarm")
endif()

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(Greeter PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

# Link dependencies
target_link_libraries(Greeter PRIVATE fmt::fmt)

# Android 15+ / 16 KB page-size devices (Play requirement): align ELF LOAD segments.
# See https://developer.android.com/guide/practices/page-sizes
if(ANDROID)
  target_link_options(Greeter PRIVATE "LINKER:-z,max-page-size=16384")
endif()
