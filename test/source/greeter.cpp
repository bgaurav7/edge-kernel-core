#include <cortexkernel/greeter/Greeter.h>
#include <doctest/doctest.h>
#include <greeter/version.h>

#include <string>
#include <string_view>

#ifndef CORTEX_KERNEL_EXPECTED_VERSION
#error CORTEX_KERNEL_EXPECTED_VERSION must be defined by test/CMakeLists.txt
#endif

TEST_CASE("CortexKernelGreeter greet") {
  const auto greeter = cortexkernel::greeter::Greeter::make("Tests");

  CHECK(greeter->greet(cortexkernel::greeter::LanguageCode::EN) ==
        "Hello, Tests!");
  CHECK(greeter->greet(cortexkernel::greeter::LanguageCode::DE) ==
        "Hallo Tests!");
  CHECK(greeter->greet(cortexkernel::greeter::LanguageCode::ES) ==
        "¡Hola Tests!");
  CHECK(greeter->greet(cortexkernel::greeter::LanguageCode::FR) ==
        "Bonjour Tests!");
}

TEST_CASE("CortexKernelGreeter version") {
  // greeter/version.h: macros from PackageProject (NAME CortexKernelGreeter).
  static_assert(std::string_view(CORTEXKERNELGREETER_VERSION) ==
                std::string_view(CORTEX_KERNEL_EXPECTED_VERSION));
  CHECK(std::string(CORTEXKERNELGREETER_VERSION) ==
        std::string(CORTEX_KERNEL_EXPECTED_VERSION));
}
