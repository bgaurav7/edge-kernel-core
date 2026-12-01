#include <litekernel/core/memory/Memory.h>
#include <doctest/doctest.h>
#include <memory/version.h>

#include <string>
#include <string_view>

#ifndef LITEKERNEL_EXPECTED_VERSION
#error LITEKERNEL_EXPECTED_VERSION must be defined by test/CMakeLists.txt
#endif

TEST_CASE("LiteKernelMemory greet") {
  using litekernel::core::memory::LanguageCode;
  using litekernel::core::memory::Memory;

  const auto memory = Memory::make("Tests");

  CHECK(memory->greet(LanguageCode::EN) == "Hello, Tests!");
  CHECK(memory->greet(LanguageCode::DE) == "Hallo Tests!");
  CHECK(memory->greet(LanguageCode::ES) == "¡Hola Tests!");
  CHECK(memory->greet(LanguageCode::FR) == "Bonjour Tests!");
}

TEST_CASE("LiteKernelMemory version") {
  // memory/version.h: macros from PackageProject (NAME LiteKernelMemory).
  static_assert(std::string_view(LITEKERNELMEMORY_VERSION) ==
                std::string_view(LITEKERNEL_EXPECTED_VERSION));
  CHECK(std::string(LITEKERNELMEMORY_VERSION) ==
        std::string(LITEKERNEL_EXPECTED_VERSION));
}
