#include <doctest/doctest.h>

#include <cortexkernel/kernel/Kernel.h>

// Primary library under test: full Gluecodium COMMON + Kernel Lime (matches Android :CortexKernel).
TEST_CASE("CortexKernel hello world") {
  using namespace cortexkernel::kernel;
  const auto k = Kernel::make();
  CHECK(k->hello_world() == "Hello from CortexKernel");
}
