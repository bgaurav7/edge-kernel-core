#include <cortexkernel/core/kernel/Kernel.h>
#include <cortexkernel/memory/inmemory/Memory.h>
#include <doctest/doctest.h>

namespace kernel_ns = cortexkernel::core::kernel;
namespace memory_ns = cortexkernel::memory::inmemory;

TEST_CASE("Kernel and Memory coexist in the same scope") {
  const auto kernel = kernel_ns::Kernel::make();
  const auto memory = memory_ns::Memory::make("coexist-test");
  CHECK(kernel->hello_world() == "Hello from CortexKernel");
  CHECK(memory->greet(memory_ns::LanguageCode::EN) == "Hello, coexist-test!");
}

TEST_CASE("Memory instances are independent") {
  SUBCASE("each instance retains its own name") {
    const auto alice = memory_ns::Memory::make("Alice");
    const auto bob = memory_ns::Memory::make("Bob");
    CHECK(alice->greet(memory_ns::LanguageCode::EN) == "Hello, Alice!");
    CHECK(bob->greet(memory_ns::LanguageCode::EN) == "Hello, Bob!");
  }

  SUBCASE("greetings are consistent across all supported languages") {
    const auto mem = memory_ns::Memory::make("World");
    CHECK(mem->greet(memory_ns::LanguageCode::EN) == "Hello, World!");
    CHECK(mem->greet(memory_ns::LanguageCode::DE) == "Hallo World!");
    CHECK(mem->greet(memory_ns::LanguageCode::ES) == "¡Hola World!");
    CHECK(mem->greet(memory_ns::LanguageCode::FR) == "Bonjour World!");
  }
}

TEST_CASE("Kernel response is stable across calls") {
  const auto k = kernel_ns::Kernel::make();
  CHECK(k->hello_world() == k->hello_world());
}
