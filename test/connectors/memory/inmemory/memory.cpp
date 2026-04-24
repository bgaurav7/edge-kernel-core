#include <cortexkernel/connectors/memory/inmemory/Memory.h>
#include <doctest/doctest.h>
#include <memory/version.h>

#include <string>
#include <string_view>

#ifndef CORTEX_KERNEL_EXPECTED_VERSION
#error CORTEX_KERNEL_EXPECTED_VERSION must be defined by test/CMakeLists.txt
#endif

TEST_CASE("CortexKernelMemory greet") {
  using cortexkernel::connectors::memory::inmemory::LanguageCode;
  using cortexkernel::connectors::memory::inmemory::Memory;

  const auto memory = Memory::make("Tests");

  CHECK(memory->greet(LanguageCode::EN) == "Hello, Tests!");
  CHECK(memory->greet(LanguageCode::DE) == "Hallo Tests!");
  CHECK(memory->greet(LanguageCode::ES) == "¡Hola Tests!");
  CHECK(memory->greet(LanguageCode::FR) == "Bonjour Tests!");
}

TEST_CASE("CortexKernelMemory version") {
  // memory/version.h: macros from PackageProject (NAME CortexKernelMemory).
  static_assert(std::string_view(CORTEXKERNELMEMORY_VERSION) ==
                std::string_view(CORTEX_KERNEL_EXPECTED_VERSION));
  CHECK(std::string(CORTEXKERNELMEMORY_VERSION) ==
        std::string(CORTEX_KERNEL_EXPECTED_VERSION));
}
