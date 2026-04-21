#include <cortexkernel/kernel/Kernel.h>
#include <doctest/doctest.h>

// Primary library under test: full Gluecodium COMMON + Kernel Lime (matches
// Android :CortexKernel).
TEST_CASE("CortexKernel hello world") {
  const auto k = cortexkernel::kernel::Kernel::make();
  CHECK(k->hello_world() == "Hello from CortexKernel");
}
