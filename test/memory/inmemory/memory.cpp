#include <edgekernel/core/memory/Memory.h>
#include <doctest/doctest.h>
#include <memory/version.h>

#include <string>
#include <string_view>

#ifndef EDGEKERNEL_EXPECTED_VERSION
#error EDGEKERNEL_EXPECTED_VERSION must be defined by test/CMakeLists.txt
#endif

TEST_CASE("EdgeKernelMemory greet") {
  using edgekernel::core::memory::LanguageCode;
  using edgekernel::core::memory::Memory;

  const auto memory = Memory::make("Tests");

  CHECK(memory->greet(LanguageCode::EN) == "Hello, Tests!");
  CHECK(memory->greet(LanguageCode::DE) == "Hallo Tests!");
  CHECK(memory->greet(LanguageCode::ES) == "¡Hola Tests!");
  CHECK(memory->greet(LanguageCode::FR) == "Bonjour Tests!");
}

TEST_CASE("EdgeKernelMemory version") {
  // memory/version.h: macros from PackageProject (NAME EdgeKernelMemory).
  static_assert(std::string_view(EDGEKERNELMEMORY_VERSION) ==
                std::string_view(EDGEKERNEL_EXPECTED_VERSION));
  CHECK(std::string(EDGEKERNELMEMORY_VERSION) ==
        std::string(EDGEKERNEL_EXPECTED_VERSION));
}
