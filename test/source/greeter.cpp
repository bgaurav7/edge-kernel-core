#include <doctest/doctest.h>

#include "cortexkernel/greeter/Greeter.h"
#include <cortexkernel/version.h>

#include <string>

TEST_CASE("Greeter") {
  using namespace cortexkernel::greeter;

  const auto greeter = Greeter::make("Tests");

  CHECK(greeter->greet(LanguageCode::EN) == "Hello, Tests!");
  CHECK(greeter->greet(LanguageCode::DE) == "Hallo Tests!");
  CHECK(greeter->greet(LanguageCode::ES) == "¡Hola Tests!");
  CHECK(greeter->greet(LanguageCode::FR) == "Bonjour Tests!");
}

TEST_CASE("Greeter version") {
  static_assert(std::string_view(CORTEXKERNEL_VERSION) == std::string_view("1.0"));
  CHECK(std::string(CORTEXKERNEL_VERSION) == std::string("1.0"));
}
