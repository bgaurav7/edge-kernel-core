#include <cortexkernel/memory/Memory.h>
#include <doctest/doctest.h>
#include <memory/version.h>

#include <string>
#include <string_view>

#ifndef CORTEX_KERNEL_EXPECTED_VERSION
#error CORTEX_KERNEL_EXPECTED_VERSION must be defined by test/CMakeLists.txt
#endif

TEST_CASE("CortexKernelMemory greet") {
  const auto memory = cortexkernel::memory::Memory::make("Tests");

  CHECK(memory->greet(cortexkernel::memory::LanguageCode::EN) ==
        "Hello, Tests!");
  CHECK(memory->greet(cortexkernel::memory::LanguageCode::DE) ==
        "Hallo Tests!");
  CHECK(memory->greet(cortexkernel::memory::LanguageCode::ES) ==
        "¡Hola Tests!");
  CHECK(memory->greet(cortexkernel::memory::LanguageCode::FR) ==
        "Bonjour Tests!");
}

TEST_CASE("CortexKernelMemory version") {
  // memory/version.h: macros from PackageProject (NAME CortexKernelMemory).
  static_assert(std::string_view(CORTEXKERNELMEMORY_VERSION) ==
                std::string_view(CORTEX_KERNEL_EXPECTED_VERSION));
  CHECK(std::string(CORTEXKERNELMEMORY_VERSION) ==
        std::string(CORTEX_KERNEL_EXPECTED_VERSION));
}
