#include <edgekernel/core/memory/Memory.h>
#include <doctest/doctest.h>

namespace memory_ns = edgekernel::core::memory;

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
